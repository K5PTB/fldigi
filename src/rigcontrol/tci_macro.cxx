// ----------------------------------------------------------------------------
// tci_macro.cxx  --  checks the command in a <RIGTCI:...> macro tag
//
// Copyright (C) 2026
//		Jeff Skerker, KM6LFY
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

// A <RIGTCI:...> tag carries exactly one TCI 2.1 set command, written as the
// specification writes it and ending in ';'. Only the commands in the table
// below are accepted. Their values are checked against the ranges the
// specification gives, because a TCI server sends no error back ("If the
// command is invalid, it is ignored."): this check is the only way the
// operator learns that a macro was wrong.

#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "tci_macro.h"

namespace {

enum value_kind {
	V_RX,        // receiver / transceiver number: whole number, 0 or more, and
	             // below the server's count when the count is known
	V_INDEX,     // whole number, 0 or more (frequency in Hz)
	V_INTEGER,   // whole number; range checked
	V_EDGE,      // whole number, no range (Hz, may be negative: filter edge,
	             // RIT / XIT offset)
	V_BOOL,      // true / false
	V_WORD,      // one of a list of words, any case
	V_NAME,      // one word of letters and digits, any case (a mode name)
	V_TEXT,      // any text (not empty, no spaces, ',' or ';')
	V_CWTEXT     // CW text: printable ASCII, spaces allowed (see cw_text_check)
};

struct value_rule {
	value_kind         kind;
	double             lo, hi;   // range for V_INTEGER
	const char        *what;     // name of the value, for messages
	const char *const *words;    // V_WORD: upper-case words, 0-terminated
};

// AGC_MODE arg2: "List of supported modes: normal; fast; off." -- "the case of
// a set value does not matter. An unknown mode is ignored."
const char *const agc_modes[] = { "NORMAL", "FAST", "OFF", 0 };

// TRX arg3: "tci - take signal from TCI audio stream. mic1 ... mic2 ...
// micPC ... ecoder2 ... If an argument is absent, the signal is taken from
// the microphone."
const char *const trx_sources[] = { "TCI", "MIC1", "MIC2", "MICPC", "ECODER2", 0 };

// Characters refused in CW text. ':' ',' ';' separate TCI commands and values;
// the specification writes them in text as '^' '~' '*' ("converted back in the
// TCI server"). '^' '~' '*' '#' '%' '{' '}' and '`' are refused as well: sent
// through AetherSDR, a FLEX-8400 keys nothing for them and, when one is the last
// character ('{' anywhere), stays in transmit with no carrier.
const char cw_text_refused[] = ":,;^~*#%{}`";

// read_args for a command that has no read form (SPOT, KEYER, ...).
const size_t NO_READ = (size_t)-1;

struct allowed_cmd {
	const char *name;        // upper case
	size_t      read_args;   // values in the read form (refused), or NO_READ
	size_t      set_args;    // values in the set form
	value_rule  rule[5];
};

// TCI Protocol 2.1, sections 4.2 "Bidirectional Control Commands" and
// 4.3 "Unidirectional Control Commands" (SPOT, KEYER, CW_MACROS_STOP,
// CW_TERMINAL). A logical value is written
// true or false, as in the specification's examples. Levels in dB are whole
// numbers here: section 4.7, note 4, "Frequencies and levels are returned as
// integers"; a decimal point would also depend on the locale.
const allowed_cmd allowed[] = {
	// VOLUME:arg1;  arg1 = volume, dB, -60..0 (-60 = no sound). Read: VOLUME;
	{ "VOLUME", 0, 1, {
		{ V_INTEGER, -60, 0, "volume", 0 } } },
	// MON_VOLUME:arg1;  arg1 = monitor volume, dB, -60..0 (-60 = no sound).
	// Read: MON_VOLUME;
	{ "MON_VOLUME", 0, 1, {
		{ V_INTEGER, -60, 0, "monitor volume", 0 } } },
	// MON_ENABLE:arg1;  arg1 = true / false. Read: MON_ENABLE;
	{ "MON_ENABLE", 0, 1, {
		{ V_BOOL, 0, 0, "monitor state", 0 } } },
	// AGC_MODE:arg1,arg2;  arg1 = receiver, arg2 = normal / fast / off.
	// Read: AGC_MODE:arg1;
	{ "AGC_MODE", 1, 2, {
		{ V_RX, 0, 0, "receiver", 0 },
		{ V_WORD, 0, 0, "AGC mode", agc_modes } } },
	// AGC_GAIN:arg1,arg2;  arg1 = receiver, arg2 = gain, dB, -20..120.
	// Read: AGC_GAIN:arg1;
	{ "AGC_GAIN", 1, 2, {
		{ V_RX, 0, 0, "receiver", 0 },
		{ V_INTEGER, -20, 120, "AGC gain", 0 } } },
	// DRIVE:arg1,arg2;  arg1 = transceiver, arg2 = output power 0..100.
	// Read: DRIVE:arg1;
	{ "DRIVE", 1, 2, {
		{ V_RX, 0, 0, "transceiver", 0 },
		{ V_INTEGER, 0, 100, "drive", 0 } } },
	// RX_FILTER_BAND:arg1,arg2,arg3;  arg1 = receiver, arg2 = lower edge, Hz,
	// arg3 = upper edge, Hz (no range given; example 1,-2900,-70).
	// Read: RX_FILTER_BAND:arg1;
	{ "RX_FILTER_BAND", 1, 3, {
		{ V_RX, 0, 0, "receiver", 0 },
		{ V_EDGE, 0, 0, "lower filter edge", 0 },
		{ V_EDGE, 0, 0, "upper filter edge", 0 } } },
	// TUNE_DRIVE:arg1,arg2;  arg1 = transceiver, arg2 = output power in Tune
	// mode, 0..100. Read: TUNE_DRIVE:arg1;
	{ "TUNE_DRIVE", 1, 2, {
		{ V_RX, 0, 0, "transceiver", 0 },
		{ V_INTEGER, 0, 100, "tune drive", 0 } } },
	// VFO:arg1,arg2,arg3;  arg1 = receiver, arg2 = channel (A/B), arg3 =
	// frequency, Hz. Read: VFO:arg1,arg2;
	{ "VFO", 2, 3, {
		{ V_RX, 0, 0, "receiver", 0 },
		{ V_INTEGER, 0, 1, "channel", 0 },
		{ V_INDEX, 0, 0, "frequency", 0 } } },
	// MODULATION:arg1,arg2;  arg1 = receiver, arg2 = mode (string). The modes
	// are the server's own (MODULATIONS_LIST), so only the form is checked.
	// Read: MODULATION:arg1;
	{ "MODULATION", 1, 2, {
		{ V_RX, 0, 0, "receiver", 0 },
		{ V_NAME, 0, 0, "mode", 0 } } },
	// SPOT:arg1,arg2,arg3,arg4,arg5;  arg1 = callsign, arg2 = mode type,
	// arg3 = frequency, Hz, arg4 = ARGB colour, arg5 = additional text.
	// No read form. All five are required here: the server drops empty
	// arguments when it parses (section 4.7, note 1), which would shift the
	// values after them.
	{ "SPOT", NO_READ, 5, {
		{ V_TEXT, 0, 0, "callsign", 0 },
		{ V_TEXT, 0, 0, "mode", 0 },
		{ V_INDEX, 0, 0, "frequency", 0 },
		{ V_INTEGER, 0, 4294967295.0, "colour", 0 },
		{ V_TEXT, 0, 0, "text", 0 } } },
	// ---- Receive settings (fldigi-tci-aether-testing, batch 3a). Each
	// "rN" is the receiver, "tN" the transceiver; a state is true / false.
	// Some DSP commands work only in some modes: the server then answers
	// with its current state (the specification's notes).
	// RX_NB_ENABLE:rN,state;  noise blanker. Read: RX_NB_ENABLE:rN;
	{ "RX_NB_ENABLE", 1, 2, {
		{ V_RX, 0, 0, "receiver", 0 },
		{ V_BOOL, 0, 0, "state", 0 } } },
	// RX_NB_PARAM:rN,threshold,duration;  threshold 1..100, pulse duration
	// 1..300; both are needed in the set form. Read: RX_NB_PARAM:rN;
	{ "RX_NB_PARAM", 1, 3, {
		{ V_RX, 0, 0, "receiver", 0 },
		{ V_INTEGER, 1, 100, "threshold", 0 },
		{ V_INTEGER, 1, 300, "pulse duration", 0 } } },
	// RX_NR_ENABLE:rN,state;  noise reduction. Read: RX_NR_ENABLE:rN;
	{ "RX_NR_ENABLE", 1, 2, {
		{ V_RX, 0, 0, "receiver", 0 },
		{ V_BOOL, 0, 0, "state", 0 } } },
	// RX_ANF_ENABLE:rN,state;  automatic notch filter.
	{ "RX_ANF_ENABLE", 1, 2, {
		{ V_RX, 0, 0, "receiver", 0 },
		{ V_BOOL, 0, 0, "state", 0 } } },
	// RX_APF_ENABLE:rN,state;  analog peak filter.
	{ "RX_APF_ENABLE", 1, 2, {
		{ V_RX, 0, 0, "receiver", 0 },
		{ V_BOOL, 0, 0, "state", 0 } } },
	// RX_NF_ENABLE:rN,state;  notch filters.
	{ "RX_NF_ENABLE", 1, 2, {
		{ V_RX, 0, 0, "receiver", 0 },
		{ V_BOOL, 0, 0, "state", 0 } } },
	// RX_ANC_ENABLE:rN,state;  adaptive noise cancellation.
	{ "RX_ANC_ENABLE", 1, 2, {
		{ V_RX, 0, 0, "receiver", 0 },
		{ V_BOOL, 0, 0, "state", 0 } } },
	// RX_BIN_ENABLE:rN,state;  pseudo stereo (binaural).
	{ "RX_BIN_ENABLE", 1, 2, {
		{ V_RX, 0, 0, "receiver", 0 },
		{ V_BOOL, 0, 0, "state", 0 } } },
	// RX_DSE_ENABLE:rN,state;  digital surround effect (CW).
	{ "RX_DSE_ENABLE", 1, 2, {
		{ V_RX, 0, 0, "receiver", 0 },
		{ V_BOOL, 0, 0, "state", 0 } } },
	// MUTE:state;  main volume muted. Read: MUTE;
	{ "MUTE", 0, 1, {
		{ V_BOOL, 0, 0, "state", 0 } } },
	// RX_MUTE:rN,state;  one receiver muted. Read: RX_MUTE:rN;
	{ "RX_MUTE", 1, 2, {
		{ V_RX, 0, 0, "receiver", 0 },
		{ V_BOOL, 0, 0, "state", 0 } } },
	// RX_VOLUME:rN,channel,dB;  -60..0 dB (-60 = no sound).
	// Read: RX_VOLUME:rN,channel;
	{ "RX_VOLUME", 2, 3, {
		{ V_RX, 0, 0, "receiver", 0 },
		{ V_INTEGER, 0, 1, "channel", 0 },
		{ V_INTEGER, -60, 0, "volume", 0 } } },
	// RX_BALANCE:rN,channel,dB;  -40..40 dB (negative lowers the left
	// channel, positive the right). Read: RX_BALANCE:rN,channel;
	{ "RX_BALANCE", 2, 3, {
		{ V_RX, 0, 0, "receiver", 0 },
		{ V_INTEGER, 0, 1, "channel", 0 },
		{ V_INTEGER, -40, 40, "balance", 0 } } },
	// SQL_ENABLE:rN,state;  squelch. Read: SQL_ENABLE:rN;
	{ "SQL_ENABLE", 1, 2, {
		{ V_RX, 0, 0, "receiver", 0 },
		{ V_BOOL, 0, 0, "state", 0 } } },
	// SQL_LEVEL:rN,dB;  squelch threshold -140..0 dB. Read: SQL_LEVEL:rN;
	{ "SQL_LEVEL", 1, 2, {
		{ V_RX, 0, 0, "receiver", 0 },
		{ V_INTEGER, -140, 0, "squelch level", 0 } } },
	// RIT_ENABLE:rN,state;  Read: RIT_ENABLE:rN;
	{ "RIT_ENABLE", 1, 2, {
		{ V_RX, 0, 0, "receiver", 0 },
		{ V_BOOL, 0, 0, "state", 0 } } },
	// RIT_OFFSET:rN,Hz;  (no range given; example 0,500). Read: RIT_OFFSET:rN;
	{ "RIT_OFFSET", 1, 2, {
		{ V_RX, 0, 0, "receiver", 0 },
		{ V_EDGE, 0, 0, "RIT offset", 0 } } },
	// LOCK:rN,state;  tuning frequency lock. Read: LOCK:rN;
	{ "LOCK", 1, 2, {
		{ V_RX, 0, 0, "receiver", 0 },
		{ V_BOOL, 0, 0, "state", 0 } } },
	// DIGL_OFFSET:Hz;  DIGL mode offset, 0..4000 Hz. Read: DIGL_OFFSET;
	{ "DIGL_OFFSET", 0, 1, {
		{ V_INTEGER, 0, 4000, "DIGL offset", 0 } } },
	// DIGU_OFFSET:Hz;  DIGU mode offset, 0..4000 Hz. Read: DIGU_OFFSET;
	{ "DIGU_OFFSET", 0, 1, {
		{ V_INTEGER, 0, 4000, "DIGU offset", 0 } } },
	// RX_CHANNEL_ENABLE:rN,channel,state;  the second channel (VFO B).
	// Read: RX_CHANNEL_ENABLE:rN,channel;
	{ "RX_CHANNEL_ENABLE", 2, 3, {
		{ V_RX, 0, 0, "receiver", 0 },
		{ V_INTEGER, 0, 1, "channel", 0 },
		{ V_BOOL, 0, 0, "state", 0 } } },
	// XIT_ENABLE:tN,state;  Read: XIT_ENABLE:tN;
	{ "XIT_ENABLE", 1, 2, {
		{ V_RX, 0, 0, "transceiver", 0 },
		{ V_BOOL, 0, 0, "state", 0 } } },
	// XIT_OFFSET:tN,Hz;  (no range given; example 0,-350). Read: XIT_OFFSET:tN;
	{ "XIT_OFFSET", 1, 2, {
		{ V_RX, 0, 0, "transceiver", 0 },
		{ V_EDGE, 0, 0, "XIT offset", 0 } } },
	// SPLIT_ENABLE:tN,state;  Read: SPLIT_ENABLE:tN;
	{ "SPLIT_ENABLE", 1, 2, {
		{ V_RX, 0, 0, "transceiver", 0 },
		{ V_BOOL, 0, 0, "state", 0 } } },
	// CW_KEYER_SPEED:wpm;  1..60 WPM. Read: CW_KEYER_SPEED;
	{ "CW_KEYER_SPEED", 0, 1, {
		{ V_INTEGER, 1, 60, "CW keyer speed", 0 } } },
	// CW_MACROS_SPEED:wpm;  1..60 WPM. Read: CW_MACROS_SPEED;
	{ "CW_MACROS_SPEED", 0, 1, {
		{ V_INTEGER, 1, 60, "CW macros speed", 0 } } },
	// CW_MACROS_DELAY:ms;  delay before CW transmission starts, 10..1000 ms.
	// Read: CW_MACROS_DELAY;
	{ "CW_MACROS_DELAY", 0, 1, {
		{ V_INTEGER, 10, 1000, "CW macros delay", 0 } } },
	// ---- Keying without text (batch 3b). These make the radio transmit.
	// TRX, TUNE and a KEYER press stay on until their own "false" arrives.
	// TRX:tN,state[,source];  transmit on / off; source optional (see
	// trx_sources). Read: TRX:tN;
	{ "TRX", 1, 3, {
		{ V_RX, 0, 0, "transceiver", 0 },
		{ V_BOOL, 0, 0, "state", 0 },
		{ V_WORD, 0, 0, "signal source", trx_sources } } },
	// TUNE:tN,state;  Tune mode on / off. Read: TUNE:tN;
	{ "TUNE", 1, 2, {
		{ V_RX, 0, 0, "transceiver", 0 },
		{ V_BOOL, 0, 0, "state", 0 } } },
	// KEYER:tN,state,ms;  CW key pressed (true) / released (false); ms = how
	// long the state that this event ends lasted. "All three arguments are
	// mandatory." "Works in CW mode only." No read form; no range given.
	{ "KEYER", NO_READ, 3, {
		{ V_RX, 0, 0, "transceiver", 0 },
		{ V_BOOL, 0, 0, "key state", 0 },
		{ V_INDEX, 0, 0, "duration (ms)", 0 } } },
	// CW_MACROS_STOP;  "Immediate stop of CW transmission." No values.
	{ "CW_MACROS_STOP", NO_READ, 0, { } },
	// CW_TERMINAL:tN,state;  terminal mode: "the transceiver stays in TX
	// after the macro has been sent." "Both arguments are mandatory."
	{ "CW_TERMINAL", NO_READ, 2, {
		{ V_RX, 0, 0, "transceiver", 0 },
		{ V_BOOL, 0, 0, "state", 0 } } },
	// ---- CW text (batch 3c). These make the radio transmit.
	// CW_MACROS:tN,text;  "|SK|" joins letters into one sign, '<' lowers the
	// speed by 5 WPM ('>' raises it, but a '>' ends a fldigi tag).
	{ "CW_MACROS", NO_READ, 2, {
		{ V_RX, 0, 0, "transceiver", 0 },
		{ V_CWTEXT, 0, 0, "CW text", 0 } } },
	// CW_MSG:tN,prefix,callsign,suffix;  the parts are joined with single
	// spaces; prefix "_" = none; "RA6LH$2" sends the callsign twice. The
	// one-value form CW_MSG:callsign; (a correction while the callsign is still
	// waiting to be sent) is not allowed: a button cannot know that moment.
	{ "CW_MSG", NO_READ, 4, {
		{ V_RX, 0, 0, "transceiver", 0 },
		{ V_CWTEXT, 0, 0, "prefix", 0 },
		{ V_CWTEXT, 0, 0, "callsign", 0 },
		{ V_CWTEXT, 0, 0, "suffix", 0 } } },
};

// Set values that may be left out at the end: TRX's source ("If an
// argument is absent, the signal is taken from the microphone.").
struct optional_tail { const char *name; size_t count; };
const optional_tail optional_tails[] = { { "TRX", 1 } };

// Spaces are allowed only in a command that carries CW text.
bool takes_cw_text(const allowed_cmd &a)
{
	for (size_t i = 0; i < a.set_args && i < 5; i++)
		if (a.rule[i].kind == V_CWTEXT) return true;
	return false;
}

const allowed_cmd *find_allowed(const std::string &name)
{
	for (size_t i = 0; i < sizeof(allowed) / sizeof(allowed[0]); i++)
		if (name == allowed[i].name) return &allowed[i];
	return 0;
}

size_t optional_count(const char *name)
{
	for (size_t i = 0; i < sizeof(optional_tails) / sizeof(optional_tails[0]); i++)
		if (std::string(name) == optional_tails[i].name) return optional_tails[i].count;
	return 0;
}

std::string upper(std::string s)
{
	for (size_t i = 0; i < s.size(); i++)
		s[i] = (char)toupper((unsigned char)s[i]);
	return s;
}

// optional '-', then one or more digits
// (long long: a long is 32 bits on Windows, too small for a SPOT colour)
bool whole_number(const std::string &s, long long &out)
{
	size_t i = (!s.empty() && s[0] == '-') ? 1 : 0;
	if (i == s.size()) return false;
	for (size_t j = i; j < s.size(); j++)
		if (!isdigit((unsigned char)s[j])) return false;
	errno = 0;
	out = strtoll(s.c_str(), 0, 10);
	return errno == 0;
}

std::string range_text(const value_rule &r)
{
	char buf[64];
	snprintf(buf, sizeof(buf), "%.10g..%.10g", r.lo, r.hi);
	return buf;
}

// "normal, fast or off"
std::string word_list(const char *const *w)
{
	std::string out;
	for (size_t i = 0; w[i]; i++) {
		if (i) out += w[i + 1] ? ", " : " or ";
		for (const char *c = w[i]; *c; c++)
			out += (char)tolower((unsigned char)*c);
	}
	return out;
}

std::string check_value(const std::string &name, const value_rule &r,
                        const std::string &v, int trx_count)
{
	long long n = 0;
	switch (r.kind) {
	case V_RX:
		if (!whole_number(v, n) || n < 0)
			return name + ": " + r.what + " must be a whole number, 0 or more";
		if (trx_count > 0 && n >= trx_count) {
			char buf[96];
			snprintf(buf, sizeof(buf), " is outside 0..%d (the server reports %d %s%s)",
			         trx_count - 1, trx_count, r.what, trx_count == 1 ? "" : "s");
			return name + ": " + r.what + " " + v + buf;
		}
		break;
	case V_INDEX:
		if (!whole_number(v, n) || n < 0)
			return name + ": " + r.what + " must be a whole number, 0 or more";
		break;
	case V_EDGE:
		if (!whole_number(v, n))
			return name + ": " + r.what + " must be a whole number (Hz)";
		break;
	case V_INTEGER:
		if (!whole_number(v, n))
			return name + ": " + r.what + " must be a whole number";
		if (n < r.lo || n > r.hi)
			return name + ": " + r.what + " " + v + " is outside " + range_text(r);
		break;
	case V_BOOL: {
		const std::string u = upper(v);
		if (u != "TRUE" && u != "FALSE")
			return name + ": " + r.what + " must be true or false";
		break;
	}
	case V_WORD: {
		const std::string u = upper(v);
		for (size_t i = 0; r.words[i]; i++)
			if (u == r.words[i]) return "";
		return name + ": " + r.what + " must be " + word_list(r.words);
	}
	case V_NAME:
		for (size_t i = 0; i < v.size(); i++)
			if (!isalnum((unsigned char)v[i]))
				return name + ": " + r.what + " must be letters and digits";
		break;
	case V_TEXT:
		// Empty values, spaces, ',' and ';' are refused before this point.
		break;
	case V_CWTEXT: {
		if (v.find_first_not_of(' ') == std::string::npos)
			return name + ": " + r.what + " is empty";
		for (size_t i = 0; i < v.size(); i++) {
			const unsigned char c = (unsigned char)v[i];
			if (c < 0x20 || c > 0x7E)
				return name + ": " + r.what + " may hold only plain ASCII letters,"
				       " digits, spaces and signs";
			for (const char *x = cw_text_refused; *x; x++)
				if ((char)c == *x)
					return name + ": " + r.what + " cannot hold '" +
					       std::string(1, (char)c) + "'";
		}
		break;
	}
	}
	return "";
}

} // namespace

std::string tci_macro_frame_check(const std::string &cmd)
{
	if (cmd.empty())
		return "empty command";
	if (cmd[cmd.size() - 1] != ';')
		return "missing final ;";
	if (cmd.find(';') != cmd.size() - 1)
		return "one command per tag";
	return "";
}

std::string tci_macro_check(const std::string &cmd, int trx_count)
{
	if (cmd.empty())
		return "empty command";
	// Spaces are allowed only inside CW text: look the command up first.
	const size_t name_end = cmd.find_first_of(":;");
	const allowed_cmd *by_name =
		find_allowed(upper(cmd.substr(0, name_end == std::string::npos ? cmd.size() : name_end)));
	if (!by_name || !takes_cw_text(*by_name))
		for (size_t i = 0; i < cmd.size(); i++)
			if (isspace((unsigned char)cmd[i]))
				return "spaces are not allowed";
	const std::string frame = tci_macro_frame_check(cmd);
	if (!frame.empty())
		return frame;

	const std::string body = cmd.substr(0, cmd.size() - 1);
	const size_t colon = body.find(':');
	const std::string name =
		upper(colon == std::string::npos ? body : body.substr(0, colon));
	if (name.empty())
		return "missing command name";

	const allowed_cmd *a = find_allowed(name);
	if (!a)
		return name + " is not allowed";

	// Values, split on ','. An empty field stays an empty value.
	std::vector<std::string> args;
	if (colon != std::string::npos) {
		const std::string list = body.substr(colon + 1);
		size_t p = 0;
		for (;;) {
			const size_t q = list.find(',', p);
			args.push_back(list.substr(p, q == std::string::npos ? q : q - p));
			if (q == std::string::npos) break;
			p = q + 1;
		}
	}

	for (size_t i = 0; i < args.size(); i++)
		if (args[i].empty()) return name + ": empty value";
	if (args.size() == a->read_args)
		return cmd + " is a read, not a set";
	// A ',' inside CW text would split it into more values.
	if (args.size() > a->set_args && a->set_args > 0 &&
	    a->rule[a->set_args - 1].kind == V_CWTEXT)
		return name + ": " + a->rule[a->set_args - 1].what + " cannot hold ','";
	const size_t optional = optional_count(a->name);
	if (args.size() > a->set_args || args.size() + optional < a->set_args) {
		char buf[32];
		if (optional)
			snprintf(buf, sizeof(buf), "%u or %u values",
			         (unsigned)(a->set_args - optional), (unsigned)a->set_args);
		else
			snprintf(buf, sizeof(buf), "%u %s", (unsigned)a->set_args,
			         a->set_args == 1 ? "value" : "values");
		return name + " needs " + buf;
	}
	for (size_t i = 0; i < args.size(); i++) {
		const std::string why = check_value(name, a->rule[i], args[i], trx_count);
		if (!why.empty()) return why;
	}
	return "";
}
