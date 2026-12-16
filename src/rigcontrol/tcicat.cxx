// ----------------------------------------------------------------------------
// tcicat.cxx  --  TCI (Transceiver Control Interface) rig-control adapter
//                 for fldigi
//
// Copyright (C) 2026
//		Dave Freese, W1HKJ
//		Chris, KC2RGW (TCI receive attenuator, ported from upstream fldigi)
//
// This file is part of fldigi.
//
// Fldigi is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// Fldigi is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with fldigi.  If not, see <http://www.gnu.org/licenses/>.
// ----------------------------------------------------------------------------

#include <config.h>

#include <string>
#include <cstdio>
#include <cctype>
#include <atomic>
#include <cmath>

#include <FL/Fl.H>
#include <FL/Fl_Spinner.H>

#include "tcicat.h"
#include "tci_io.h"

#include "fl_digi.h"
#include "trx.h"
#include "configuration.h"
#include "rigsupport.h"
#include "rigxml.h"       // LSBmodes
#include "confdialog.h"   // menuTciRx -- the Rig selector this file populates
#include "threads.h"
#include "misc.h"
#include "debug.h"
#include "status.h"
#include "soundconf.h"

LOG_FILE_SOURCE(debug::LOG_RIGCONTROL);

// The mode menu when the server sends no modulations_list (matches flrig's
// tcisdr.cxx vTCI_modes[]); a server that sends one gets its own list
// instead (tci_fill_mode_menu). Stage 1 does not
// implement bandwidth control, so qso_opBW is left deactivated for TCI,
// matching init_NoRig_RigDialog()'s placeholder approach.
static const char *tci_modes[] = {
	"AM", "SAM", "DSB", "LSB", "USB", "CW", "NFM", "DIGL", "DIGU", "WFM", "DRM"
};

// ---------------------------------------------------------------------------
// Link watchdog -- notice a dead TCI connection and re-establish it.
//
// Without this, a server restart or network drop was permanent: the receiver
// thread exits, receiver_active goes false, and nothing anywhere retries --
// the Reconnect button ("Press only if you change the address/port") was the
// only way back, and in the default full-duplex audio config SoundTCI::Read()
// keeps pulling an empty ring forever, which is indistinguishable from a
// quiet band. The reported field symptom is exactly this: "the audio feed
// breaks and can't be recovered."
//
// The watchdog runs on the FLTK main thread via Fl::add_timeout -- the same
// thread that owns every other tci_open()/tci_close() call, so no new
// synchronization is introduced. The receiver thread cannot rebuild the
// socket itself: swapping ws needs run_mutex, and taking run_mutex on the
// receiver thread deadlocks against tci_close()'s join-under-lock.
//
// Recovery is complete once tci_open() succeeds: it bumps
// connection_generation, which SoundTCI::Read() observes to re-subscribe RX
// audio (audio_start), and the server's initial parameter burst repopulates
// CAT state through handle_message() as on any fresh connect.
//
// Cost bound: a reconnect attempt to a host that silently drops SYNs blocks
// this thread for up to WS_CONNECT_TIMEOUT_SEC (10 s, WSclient.cxx) -- the
// same bound tci_init() already accepts at config-apply. The exponential
// backoff below keeps that worst case to one bounded stall per retry,
// decaying to one per TCI_RETRY_MAX_S; the common failure (server process
// restarting, host alive) refuses instantly and costs nothing.
// ---------------------------------------------------------------------------
static const double TCI_WATCHDOG_PERIOD_S = 2.0;  // probe cadence while healthy
static const double TCI_RETRY_MIN_S       = 5.0;  // first retry delay
static const double TCI_RETRY_MAX_S       = 60.0; // backoff ceiling

// Atomic: written on the FLTK main thread (arm/disarm) but read from
// trx_thread via tci_watchdog_active() in SoundTCI::Open(). Plain-bool access
// across threads is a data race; the value is only ever a flag, so a relaxed
// atomic is enough to make the read well-defined. The other two watchdog
// statics stay plain -- they are touched only on the main thread.
static std::atomic<bool> tci_watchdog_armed(false);
static double tci_retry_delay = TCI_RETRY_MIN_S;

// False until tci_init() has completed once this run. Distinguishes the
// watchdog's two jobs: RE-connecting a link that was up (tci_open() alone --
// the rig dialog and waterfall state already reflect TCI) versus completing a
// COLD START where fldigi came up before the server did and full init (rig
// dialog, waterfall QSY) is still pending.
static bool tci_ever_connected = false;

static void tci_watchdog_cb(void *)
{
	if (!tci_watchdog_armed) return;

	if (tci_connected()) {
		tci_retry_delay = TCI_RETRY_MIN_S;
		Fl::repeat_timeout(TCI_WATCHDOG_PERIOD_S, tci_watchdog_cb);
		return;
	}

	if (!tci_ever_connected) {
		// Start-order durability: fldigi launched before the TCI server.
		// Run the FULL init path, not a bare tci_open() -- the rig dialog is
		// still in its no-CAT state and the waterfall isn't QSY-enabled.
		// tci_init() arms a fresh watchdog timeout itself on success, so do
		// not also repeat_timeout here (that would leave two timers pending).
		if (tci_init()) {
			LOG_INFO("%s", "TCI server appeared -- rig control initialized");
			wf->USB(true);
			wf->setQSY(1);
			return;
		}
	}
	else {
		LOG_WARN("TCI link down -- reconnecting to %s:%s",
			progdefaults.tci_ip_address.c_str(),
			progdefaults.tci_ip_port.c_str());

		// tci_open() retires the dead receiver thread itself (its "if (ws)
		// tci_close()" preamble) before connecting anew.
		tci_open(progdefaults.tci_ip_address, progdefaults.tci_ip_port);

		if (tci_connected()) {
			LOG_INFO("%s", "TCI link re-established");
			tci_retry_delay = TCI_RETRY_MIN_S;
			Fl::repeat_timeout(TCI_WATCHDOG_PERIOD_S, tci_watchdog_cb);
			return;
		}
	}

	Fl::repeat_timeout(tci_retry_delay, tci_watchdog_cb);
	tci_retry_delay = tci_retry_delay * 2.0 > TCI_RETRY_MAX_S
		? TCI_RETRY_MAX_S : tci_retry_delay * 2.0;
}

// Arm the watchdog in COLD-START mode: TCI is the user's configured backend
// but the server hasn't answered yet this run. Called by configuration.cxx's
// initInterface() fallback instead of silently un-configuring TCI, so "start
// fldigi first, start the radio server whenever" just works -- the watchdog
// completes the full init when the server appears. The immediate "TCI server
// not responding" feedback still fires first, so a typo'd address/port is
// still surfaced to a user standing at the config dialog.
void tci_watchdog_arm_pending()
{
	tci_ever_connected = false;
	tci_watchdog_armed = true;
	tci_retry_delay = TCI_RETRY_MIN_S;
	Fl::remove_timeout(tci_watchdog_cb); // never two pending
	Fl::add_timeout(TCI_RETRY_MIN_S, tci_watchdog_cb);
}

// Is reconnection being handled? SoundTCI::Open() keys its
// throw-vs-open-pending decision on this: with the watchdog armed, a
// disconnected open may proceed (audio self-subscribes on the
// connection_generation bump when the link lands, and the silence-filling
// read callback keeps the interim safe and paced); without it, nothing
// would ever recover the device, so failing loudly remains correct.
bool tci_watchdog_active()
{
	return tci_watchdog_armed;
}

bool tci_init()
{
	std::string address = progdefaults.tci_ip_address;
	std::string port = progdefaults.tci_ip_port;

	// Push the configured receiver in BEFORE opening: tci_io.cxx is
	// protocol-only and never reads progdefaults, and the init burst starts
	// arriving the moment the socket is up. Setting it afterwards would race
	// the first vfo:/modulation: reports, which are filtered by receiver.
	// The value is re-clamped against trx_count when that arrives.
	tci_set_receiver(progdefaults.tci_receiver);

	tci_open(address, port);

	// tci_open() starts the receiver thread and returns immediately; the
	// WebSocket handshake happens asynchronously. Give it a short window
	// to complete before deciding whether to fall back to no-CAT, mirroring
	// hamlib_init()'s live-response check.
	int tries = 20; // ~200ms
	while (tries-- && !tci_running())
		MilliSleep(10);

	if (!tci_running()) {
		LOG_ERROR("%s", "TCI server not responding");
		tci_close();
		return false;
	}

	LOG_INFO("TCI connected: %s:%s", address.c_str(), port.c_str());

	init_Tci_RigDialog();

	// Arm the watchdog. A failed initial connect does not reach here -- it
	// returns false above and configuration.cxx decides whether to arm the
	// cold-start retry (tci_watchdog_arm_pending) after surfacing the
	// failure to the user.
	tci_ever_connected = true;
	tci_watchdog_armed = true;
	tci_retry_delay = TCI_RETRY_MIN_S;
	Fl::remove_timeout(tci_watchdog_cb); // never two pending
	Fl::add_timeout(TCI_WATCHDOG_PERIOD_S, tci_watchdog_cb);

	return true;
}

// The user changed the Rig selection (Rig Control/TCI -> Rig). Called from the
// FLTK main thread.
//
// Audio deliberately is NOT re-subscribed here: SoundTCI::Read() notices
// tci_receiver() no longer matches what it subscribed to and does the
// stop/discard/start itself, because it runs on trx_thread and is the only
// thread allowed to move the RX ring's read index.
//
// What this DOES do is ask the new receiver for its current state. Every
// inbound report is filtered by receiver, so without a re-read the frequency
// and mode on screen would stay at the old receiver's values until the new
// one happened to change by itself -- looking exactly like the switch had not
// taken effect.
void tci_apply_receiver()
{
	tci_set_receiver(progdefaults.tci_receiver);

	if (!tci_running()) return;

	char cmd[32];
	// TCI read form: name:args; with the value omitted (spec section 4.2).
	snprintf(cmd, sizeof(cmd), "vfo:%d,0;", tci_receiver());
	tci_send(cmd);
	snprintf(cmd, sizeof(cmd), "modulation:%d;", tci_receiver());
	tci_send(cmd);
	snprintf(cmd, sizeof(cmd), "rx_smeter:%d,0;", tci_receiver());
	tci_send(cmd);

	LOG_INFO("TCI receiver -> RX%d (of %d reported)",
		tci_receiver() + 1, tci_trx_count());
}

void tci_cat_close()
{
	// Disarm first: this is the user/config-driven teardown, the one case
	// where a downed link must STAY down.
	tci_watchdog_armed = false;
	tci_ever_connected = false;
	Fl::remove_timeout(tci_watchdog_cb);

	tci_close();
}

void tci_set_qsy(unsigned long long f)
{
	tci_setfreq(f);
	if (wf) {
		wf->rfcarrier(f);
		wf->movetocenter();
	}
	show_frequency(f);
	LOG_VERBOSE("set qsy: %llu", f);
}

void tci_setfreq(unsigned long long f)
{
	if (!tci_running()) return;
	char cmd[40];
	// vfo:<receiver>,<channel>,<hz>; -- channel stays 0 (VFO A); the receiver
	// is the user's Rig selection. See tci_io.h for why one index drives both
	// CAT and audio.
	snprintf(cmd, sizeof(cmd), "vfo:%d,0,%llu;", tci_receiver(), f);
	tci_send(cmd);
}

void tci_setmode(const char *md)
{
	if (!tci_running() || !md) return;
	// TCI modulation tokens are lowercase ("usb", "cw", "digu", ...), but the
	// mode menu carries the uppercase tci_modes[] labels. Sending the label
	// verbatim ("modulation:0,USB;") is ignored by a case-sensitive server, so
	// the radio never follows fldigi's mode selection. Lowercase before sending.
	std::string mode(md);
	for (size_t i = 0; i < mode.size(); i++)
		mode[i] = (char)tolower((unsigned char)mode[i]);
	char pfx[24];
	snprintf(pfx, sizeof(pfx), "modulation:%d,", tci_receiver());
	std::string cmd(pfx);
	cmd.append(mode).append(";");
	tci_send(cmd);
}

void tci_set_ptt(int on)
{
	if (!progdefaults.chkUSETCIis) return;
	if (!tci_running()) return;

	// Explicit ",tci" on key-up requests TCI-audio TX routing regardless of
	// the slice's current mode -- AetherSDR only auto-selects that route
	// for a handful of mode names (DIGU/DIGL/RTTY/FDV*) when no 3rd arg is
	// given, and fldigi users commonly run digital modes with the rig set
	// to USB/LSB rather than those literal names. Only requested when TCI
	// is actually the active TX audio backend; CAT-only PTT (soundcard/DAX
	// still carrying the audio) must not force the server onto TX_CHRONO.
	// Keys the SELECTED receiver -- the same one the TX audio is subscribed
	// to, which is guaranteed because a single index drives both (tci_io.h).
	// Transmitting on a receiver whose audio we are not feeding would be
	// silent carrier on someone else's slice.
	// Key-time warning. The panel indicator only helps someone looking at the
	// config dialog; this lands in the log next to the transmission itself,
	// which is what anyone auditing a suspect QSO will actually read.
	const int txrx = tci_tx_receiver();
	if (on && txrx >= 0 && txrx != tci_receiver()) {
		LOG_WARN("TCI: keying RX%d but the radio transmits on RX%d -- "
			"this QSO would be logged at the wrong frequency",
			tci_receiver() + 1, txrx + 1);
	}

	char cmd[40];
	if (on && progdefaults.btnAudioIOis == SND_IDX_TCI)
		snprintf(cmd, sizeof(cmd), "TRX:%d,true,tci;", tci_receiver());
	else
		snprintf(cmd, sizeof(cmd), "TRX:%d,%s;", tci_receiver(), on ? "true" : "false");
	tci_send(cmd);
}

// The mode menu: the server's modulations_list once it has sent one, else
// tci_modes[]. Main thread only. Keeps the shown mode if it is still offered,
// else USB, else the first entry.
static void tci_fill_mode_menu()
{
	std::vector<std::string> modes;
	{
		guard_lock lock(&tci_vals_mutex);
		modes = tci_vals.modes;
	}
	if (modes.empty())
		modes.assign(tci_modes, tci_modes + sizeof(tci_modes)/sizeof(tci_modes[0]));

	const std::string shown = qso_opMODE->value() ? qso_opMODE->value() : "";
	qso_opMODE->clear();
	for (size_t i = 0; i < modes.size(); i++)
		qso_opMODE->add(modes[i].c_str());
	int i = qso_opMODE->find_index(shown.c_str());
	if (i < 0) i = qso_opMODE->find_index("USB");
	qso_opMODE->index(i < 0 ? 0 : i);
}

bool init_Tci_RigDialog()
{
	LOG_DEBUG("%s", "tci");

	qso_opBW->clear();
	qso_opBW->add("  ");
	qso_opBW->index(0);
	qso_opBW->redraw();
	qso_opBW->deactivate();

	tci_fill_mode_menu();
	qso_opMODE->activate();

	// ModeIsLSB() reads LSBmodes, which only the other rig types fill
	// (init_NoRig_RigDialog, rig XML). Without this, every TCI mode is
	// treated as upper sideband. RTTY and CWR are AetherSDR's names for
	// modes the radio demodulates lower sideband.
	LSBmodes.clear();
	LSBmodes.push_back("LSB");
	LSBmodes.push_back("DIGL");
	LSBmodes.push_back("RTTY");
	LSBmodes.push_back("CWR");

	xcvr_title = "TCI";
	setTitle();

	// The init burst may already have delivered trx_count by now; refresh so
	// the Rig selector reflects the connection immediately rather than only
	// on the next trx_count change.
	tci_receiver_ui_refresh();

	return true;
}

// ----------------------------------------------------------------------------
// UI-update hooks called from tci_io.cxx's receiver thread (background
// pthread, not FLMAIN_TID). Marshal to the FLTK main thread via Fl::awake(),
// matching src/rigcontrol/xmlrpc_rig.cxx's existing pattern for the same
// purpose (the TCI receiver thread has no registered qrunner thread-id, so
// REQ()-style dispatch, as used by hamlib_loop(), is not available here).
// ----------------------------------------------------------------------------

static void tci_do_freq_update(void *)
{
	guard_lock lock(&tci_vals_mutex);
	unsigned long long f = (unsigned long long)tci_vals.A.freq;
	show_frequency(f);
	if (wf) wf->rfcarrier(f);
}

void tci_on_freq_update()
{
	Fl::awake(tci_do_freq_update);
}

static void tci_do_mode_update(void *)
{
	if (!qso_opMODE) return;
	guard_lock lock(&tci_vals_mutex);
	// value(const char*) leaves the widget unchanged if the string matches no
	// menu item, so a modulation name outside the menu would silently show a
	// stale mode. Note it rather than fail quietly.
	const std::string& m = tci_vals.A.mod;
	if (qso_opMODE->find_index(m.c_str()) >= 0) {
		qso_opMODE->value(m.c_str());
		return;
	}
	LOG_VERBOSE("TCI modulation '%s' not in mode list -- display unchanged", m.c_str());
}

void tci_on_mode_update()
{
	Fl::awake(tci_do_mode_update);
}

static void tci_do_modes_update(void *)
{
	if (!qso_opMODE) return;
	tci_fill_mode_menu();
	tci_do_mode_update(0);   // show the reported mode in the new menu
}

void tci_on_modes_update()
{
	Fl::awake(tci_do_modes_update);
}

// Rig selector (Rig Control/TCI -> Rig).
//
// All eight entries exist from startup so the receiver can be chosen before
// ever connecting -- fldigi builds its config dialog long before the TCI
// socket is up, and an empty list would make the setting unreachable offline.
// What the radio actually has is applied by GREYING the rest, not by removing
// them: an out-of-range trx is silently resolved by the server to its first
// owned slice, so a selectable RX6 on a two-slice rig would drive RX1 while
// claiming otherwise. Greyed-and-visible also explains itself -- a user who
// picked RX4 last night can see it is still there, just not currently present.
void tci_receiver_ui_refresh()
{
	if (!menuTciRx) return;   // config dialog not built yet

	// Gate on the widget's own state, never a file-scope "done once" flag:
	// Fl_Menu_::size() is 0 for an empty menu and item-count+1 once filled
	// (the terminating entry counts). A latch would leave the selector
	// permanently empty if the config dialog were ever rebuilt.
	if (menuTciRx->size() != TCI_MAX_RECEIVERS + 1) {
		menuTciRx->clear();
		for (int i = 0; i < TCI_MAX_RECEIVERS; i++) {
			char lbl[8];
			snprintf(lbl, sizeof(lbl), "RX%d", i + 1);
			menuTciRx->add(lbl);
		}
	}

	// Only a live connection can tell us what exists. Offline, leave all eight
	// selectable rather than guessing a count.
	const int have = tci_connected() ? tci_trx_count() : 0;

	for (int i = 0; i < TCI_MAX_RECEIVERS; i++) {
		int m = menuTciRx->mode(i);
		if (have > 0 && i >= have) m |= FL_MENU_INACTIVE;
		else                       m &= ~FL_MENU_INACTIVE;
		menuTciRx->mode(i, m);
	}

	// Display the CHOICE, not the clamped value in use.
	//
	// Showing the clamped value would quietly destroy the choice: the widget
	// would read back RX1 while the config still said RX4, and the next time
	// the callback fired it would write that RX1 into progdefaults -- undoing
	// the whole point of keeping requested_rx_ separate from rx_ (tci_io.cxx).
	// The greyed entry is what communicates "chosen but not currently
	// present"; the selector is not the place to also report it.
	tci_set_receiver(progdefaults.tci_receiver);
	int show = progdefaults.tci_receiver;
	if (show < 0 || show >= TCI_MAX_RECEIVERS) show = 0;
	menuTciRx->value(show);

	// The only reason to disable the whole selector is TCI CAT being off.
	// A one-receiver radio does NOT disable it -- the other entries are
	// already greyed, so nothing wrong can be picked, and leaving it live
	// lets a receiver be chosen ahead of opening a second slice, exactly as
	// it can be while offline.
	if (progdefaults.chkUSETCIis)
		menuTciRx->activate();
	else
		menuTciRx->deactivate();

	menuTciRx->redraw();

	// The mismatch warning compares against the selection, so it has to be
	// re-evaluated whenever the selection or the connection changes -- not
	// only when the server moves transmit.
	tci_tx_indicator_refresh();
}

static void tci_do_trx_count_update(void *)
{
	tci_receiver_ui_refresh();
}

void tci_on_trx_count_update()
{
	Fl::awake(tci_do_trx_count_update);
}

// Transmit-receiver indicator.
//
// A TCI client cannot move the radio's transmit assignment: an explicit
// trx:<n>,true keys wherever transmit already is. So the receiver fldigi is
// tuned to, decoding, and about to LOG is not necessarily the one the carrier
// leaves on -- and because fldigi logs a QSO at the CAT frequency, that
// divergence writes the wrong frequency into the ADIF.
//
// The server already broadcasts tx_enable:<trx>,<bool>, so this is knowable;
// it just has to be said. Shown rather than blocked: listening on one receiver
// while transmitting on another is legitimate split operation, and the
// operator is the one licensed to make that call. What is not acceptable is
// it happening silently.
void tci_tx_indicator_refresh()
{
	if (!boxTciTxRx) return;

	static std::string label;
	const int tx = tci_tx_receiver();
	const int sel = tci_receiver();

	if (!progdefaults.chkUSETCIis || !tci_connected()) {
		label = "TX: --";
		boxTciTxRx->labelcolor(FL_INACTIVE_COLOR);
	} else if (tx < 0) {
		// The server has not reported it. Say "unknown" -- never imply a
		// mismatch we have no evidence for.
		label = "TX: unknown";
		boxTciTxRx->labelcolor(FL_INACTIVE_COLOR);
	} else if (tx == sel) {
		label = "TX: RX" + std::to_string(tx + 1);
		boxTciTxRx->labelcolor(FL_FOREGROUND_COLOR);
	} else {
		// The case worth shouting about.
		label = "TX: RX" + std::to_string(tx + 1) + "  \342\206\220 not this rig!";
		boxTciTxRx->labelcolor(FL_RED);
	}

	boxTciTxRx->copy_label(label.c_str());
	boxTciTxRx->redraw();
}

static void tci_do_tx_enable_update(void *)
{
	tci_tx_indicator_refresh();
}

void tci_on_tx_enable_update()
{
	Fl::awake(tci_do_tx_enable_update);
}

static void tci_do_smeter_update(void *)
{
	guard_lock lock(&tci_vals_mutex);
	if (smeter && progStatus.meters) {
		if (!smeter->visible()) {
			if (pwrmeter) pwrmeter->hide();
			smeter->show();
		}
		smeter->value(tci_vals.A.smeter);
	}
}

void tci_on_smeter_update()
{
	Fl::awake(tci_do_smeter_update);
}

// ----------------------------------------------------------------------------
// TCI receive audio attenuator -- "RX level, dB" under Rig Control/TCI -> Rig.
//
// Ported from upstream fldigi, branch pu/df, commit 3d4e6fef ("TCI" by Chris,
// KC2RGW): tci_set_rx_level() and the end of SoundTCI::Read() in
// src/rigcontrol/tci.cxx, and the TCI_RX_LEVEL setting. Same range, same gain,
// same setting name, same tooltip. Different here: the control sits in the
// Rig Control/TCI page instead of a separate dialog; its arrows stop at the
// ends instead of wrapping (FLTK 1.4 and later; FLTK 1.3 has no switch);
// a NaN from a hand-edited settings file counts as 0 dB; every change and the
// level in use at each RX audio subscribe go to the Event log.
// ----------------------------------------------------------------------------

static const double TCI_RX_LEVEL_MIN = -50.0;
static const double TCI_RX_LEVEL_MAX = 0.0;

static double tci_rx_level_clamp(double db)
{
	if (!(db <= TCI_RX_LEVEL_MAX)) return TCI_RX_LEVEL_MAX;   // also NaN
	if (db < TCI_RX_LEVEL_MIN) return TCI_RX_LEVEL_MIN;
	return db;
}

void tci_rx_level_ui_init(Fl_Spinner *sp)
{
	sp->type(FL_FLOAT_INPUT);
	sp->range(TCI_RX_LEVEL_MIN, TCI_RX_LEVEL_MAX);
	sp->step(1.0);
#if FL_API_VERSION >= 10400
	// FLTK 1.4 wraps by default, so one click up at 0 dB would jump to -50 dB.
	sp->wrap(0);
#endif
	sp->value(tci_rx_level_clamp(progdefaults.tci_rx_level));
}

void tci_rx_level_set(double db)
{
	double was = progdefaults.tci_rx_level;
	double level = tci_rx_level_clamp(db);
	if (level != db)
		LOG_WARN("TCI RX level %g dB is outside %g .. %g dB; using %g dB",
			db, TCI_RX_LEVEL_MIN, TCI_RX_LEVEL_MAX, level);
	if (level == was) {
		LOG_INFO("TCI RX level stays at %g dB (range %g .. %g dB)",
			level, TCI_RX_LEVEL_MIN, TCI_RX_LEVEL_MAX);
		return;
	}
	progdefaults.tci_rx_level = level;
	progdefaults.changed = true;
	LOG_INFO("TCI RX level %g dB (was %g dB): TCI receive audio x %.4g",
		level, was, pow(10.0, level / 20.0));
}

void tci_rx_level_log(int rx)
{
	double db = progdefaults.tci_rx_level;
	double level = tci_rx_level_clamp(db);
	if (level != db)
		LOG_WARN("TCI RX level %g dB in the settings is outside %g .. %g dB; using %g dB",
			db, TCI_RX_LEVEL_MIN, TCI_RX_LEVEL_MAX, level);
	LOG_INFO("TCI RX%d audio: RX level %g dB (x %.4g)",
		rx + 1, level, pow(10.0, level / 20.0));
}

void tci_rx_level_apply(float *buf, size_t n)
{
	// dB of amplitude. 0 is unity. Only TCI receive audio is scaled.
	double db = tci_rx_level_clamp(progdefaults.tci_rx_level);
	if (db != 0.0) {
		float gain = (float)pow(10.0, db / 20.0);
		for (size_t i = 0; i < n; i++)
			buf[i] *= gain;
	}
}
