# fldigi (K5PTB fork) — with native TCI support

A fork of [fldigi](https://sourceforge.net/projects/fldigi/) that adds native
**TCI (Transceiver Control Interface)** support: CAT rig control **and**
full-duplex RX/TX audio over a single WebSocket connection to an
ExpertSDR / SunSDR / AetherSDR-class SDR server — with **no** hardware CAT port
and **no** virtual audio cable. Everything else is stock fldigi 4.2.13 (all the
usual digital modes, logging, etc.).

## Download & install

| Platform | How |
|----------|-----|
| **Windows 11 (x64)** | Download `fldigi-4.2.13-tci-win64.zip` from [**Releases**](https://github.com/K5PTB/fldigi/releases), unzip anywhere, run `fldigi.exe`. No installer. |
| **Linux** (x86‑64 / PC) | Download `fldigi-4.2.13-tci-x86_64.AppImage` from [**Releases**](https://github.com/K5PTB/fldigi/releases), `chmod +x` it, and run — nothing to install. Or [build from source](BUILDING.md). |
| **Linux** (ARM64 / Raspberry Pi) | Download `fldigi-4.2.13-tci-aarch64.AppImage` from [**Releases**](https://github.com/K5PTB/fldigi/releases), `chmod +x` it, and run. For 64‑bit Raspberry Pi OS (trixie) on a Pi 4 / Pi 5. |
| **macOS** (Intel & Apple Silicon) | Build from source — see **[BUILDING.md](BUILDING.md)**. |

The Windows zip and both Linux AppImages (x86‑64 and ARM64) are built by GitHub
Actions from the tagged release and each carries a `BUILD-INFO.txt` naming the
exact commit; the ARM64 build is verified on the Raspberry Pi 5. (If an AppImage
won't start with a FUSE error, run it with `APPIMAGE_EXTRACT_AND_RUN=1`, or
`sudo apt install libfuse2t64` on trixie.) There is no prebuilt **macOS** binary:
an unsigned Mac app can't be distributed without an Apple Developer certificate,
so macOS is source-build (a bundle *you* build opens normally).

## Build from source (Linux & macOS)

Full, copy-paste dependency and build steps are in **[BUILDING.md](BUILDING.md)**
(Debian/Ubuntu/Raspberry Pi OS, and macOS Intel/Apple Silicon). The shape of it:

```sh
git clone https://github.com/K5PTB/fldigi.git
cd fldigi
autoreconf -vfi        # needs gettext/autopoint — macOS also needs it on PATH; see BUILDING.md
./configure            # macOS needs an FLTK_CONFIG line — see BUILDING.md
make -C src -j4        # builds just the app (skips the man-page docs)
./src/fldigi
```

…but **install the dependencies first** — see [BUILDING.md](BUILDING.md).

## What is TCI?

TCI (Transceiver Control Interface) is a WebSocket protocol used by ExpertSDR3,
SunSDR, and AetherSDR-class SDR servers. This fork speaks it directly, so fldigi
can control the radio (frequency, mode, PTT, S-meter) **and** exchange
receive/transmit audio over one network connection — replacing both the
serial/hamlib CAT link and the soundcard / virtual-audio path a hardware setup
would otherwise need.

Select it in **Rig Control → TCI** and **Soundcard → Devices → TCI**, then set
the `ws://` address and port (default `50001`). On a multi-slice radio, choose
which receiver fldigi drives (for rig control **and** audio alike) under
**Rig Control → TCI → Rig**.

If the receive audio is too strong (the waterfall is too bright), lower it with
**Rig Control → TCI → RX level, dB**: 0 is full level, -50 the lowest. Type a
number and press **Enter**, or click the arrows: the level changes at once.
**Save** (or **Yes** when fldigi asks at exit) keeps it for the next start. It
scales only the audio fldigi receives over TCI; nothing is sent to the radio, and
other programs on the same server hear no change. Ported from upstream fldigi's
TCI client (KC2RGW).

## Sending a TCI command from a macro: `<RIGTCI:…>`

A macro button can send one TCI command to the radio, for example to set the
filter width, AGC gain or drive when you change mode:

```
<RIGTCI:RX_FILTER_BAND:0,30,2700;>
<RIGTCI:AGC_GAIN:0,75;>
<RIGTCI:DRIVE:0,20;>
```

- **One command per tag**, written as the
  [TCI Protocol 2.1](https://github.com/ExpertSDR3/TCI) specification writes
  it, ending in `;`. For several commands, use several tags.
- **Allowed commands (set forms only):**

  | Command | Form | Values (TCI 2.1) |
  |---|---|---|
  | `VOLUME` | `VOLUME:dB;` | −60 … 0 dB |
  | `MON_VOLUME` | `MON_VOLUME:dB;` | −60 … 0 dB |
  | `MON_ENABLE` | `MON_ENABLE:true;` | `true` or `false` |
  | `AGC_MODE` | `AGC_MODE:receiver,mode;` | `normal`, `fast` or `off` |
  | `AGC_GAIN` | `AGC_GAIN:receiver,dB;` | −20 … 120 dB |
  | `DRIVE` | `DRIVE:transceiver,power;` | 0 … 100 |
  | `RX_FILTER_BAND` | `RX_FILTER_BAND:receiver,low,high;` | edges in Hz |
  | `TUNE_DRIVE` | `TUNE_DRIVE:transceiver,power;` | 0 … 100 |
  | `VFO` | `VFO:receiver,channel,Hz;` | channel 0 (VFO A) or 1 (VFO B); frequency in Hz |
  | `MODULATION` | `MODULATION:receiver,mode;` | a mode the radio lists, such as `USB` |
  | `SPOT` | `SPOT:callsign,mode,Hz,colour,text;` | colour = ARGB as one number, 0 … 4294967295 |

- **Also allowed: receive and other settings (set forms only):**

  | Command | Form | Values (TCI 2.1) |
  |---|---|---|
  | `RX_NB_ENABLE` | `RX_NB_ENABLE:receiver,state;` | noise blanker, `true` or `false` |
  | `RX_NB_PARAM` | `RX_NB_PARAM:receiver,threshold,duration;` | threshold 1 … 100, pulse duration 1 … 300 |
  | `RX_NR_ENABLE` | `RX_NR_ENABLE:receiver,state;` | noise reduction |
  | `RX_ANF_ENABLE` | `RX_ANF_ENABLE:receiver,state;` | automatic notch filter |
  | `RX_APF_ENABLE` | `RX_APF_ENABLE:receiver,state;` | analog peak filter |
  | `RX_NF_ENABLE` | `RX_NF_ENABLE:receiver,state;` | notch filters |
  | `RX_ANC_ENABLE` | `RX_ANC_ENABLE:receiver,state;` | adaptive noise cancellation |
  | `RX_BIN_ENABLE` | `RX_BIN_ENABLE:receiver,state;` | pseudo stereo (binaural) |
  | `RX_DSE_ENABLE` | `RX_DSE_ENABLE:receiver,state;` | digital surround effect (CW) |
  | `MUTE` | `MUTE:state;` | main volume muted |
  | `RX_MUTE` | `RX_MUTE:receiver,state;` | one receiver muted |
  | `RX_VOLUME` | `RX_VOLUME:receiver,channel,dB;` | −60 … 0 dB |
  | `RX_BALANCE` | `RX_BALANCE:receiver,channel,dB;` | −40 … 40 dB (negative lowers the left channel) |
  | `SQL_ENABLE` | `SQL_ENABLE:receiver,state;` | squelch |
  | `SQL_LEVEL` | `SQL_LEVEL:receiver,dB;` | −140 … 0 dB |
  | `RIT_ENABLE` | `RIT_ENABLE:receiver,state;` | `true` or `false` |
  | `RIT_OFFSET` | `RIT_OFFSET:receiver,Hz;` | offset in Hz, may be negative |
  | `LOCK` | `LOCK:receiver,state;` | tuning lock |
  | `DIGL_OFFSET` | `DIGL_OFFSET:Hz;` | 0 … 4000 Hz |
  | `DIGU_OFFSET` | `DIGU_OFFSET:Hz;` | 0 … 4000 Hz |
  | `RX_CHANNEL_ENABLE` | `RX_CHANNEL_ENABLE:receiver,channel,state;` | the second channel (VFO B) |
  | `XIT_ENABLE` | `XIT_ENABLE:transceiver,state;` | `true` or `false` |
  | `XIT_OFFSET` | `XIT_OFFSET:transceiver,Hz;` | offset in Hz, may be negative |
  | `SPLIT_ENABLE` | `SPLIT_ENABLE:transceiver,state;` | `true` or `false` |
  | `CW_KEYER_SPEED` | `CW_KEYER_SPEED:wpm;` | 1 … 60 WPM |
  | `CW_MACROS_SPEED` | `CW_MACROS_SPEED:wpm;` | 1 … 60 WPM |
  | `CW_MACROS_DELAY` | `CW_MACROS_DELAY:ms;` | 10 … 1000 ms |

  A state is `true` or `false`; a channel is 0 (VFO A) or 1 (VFO B). Some
  noise-reduction commands work only in some modes (the specification lists
  them); in other modes the radio rejects the command and answers with its
  current state. `XIT_…`,
  `SPLIT_ENABLE` and the CW speed and delay change transmit settings; none of
  them makes the radio transmit.
- **Also allowed: commands that make the radio transmit (set forms only).**
  Try them into a dummy load first.

  | Command | Form | Values (TCI 2.1) |
  |---|---|---|
  | `TRX` | `TRX:transceiver,state;` or `TRX:transceiver,state,source;` | transmit on or off; source `tci`, `mic1`, `mic2`, `micpc` or `ecoder2` (without it, the microphone) |
  | `TUNE` | `TUNE:transceiver,state;` | Tune carrier on or off |
  | `KEYER` | `KEYER:transceiver,state,ms;` | CW key pressed (`true`) or released (`false`); ms = how long the state this event ends lasted (all three values needed; CW mode only) |
  | `CW_MACROS_STOP` | `CW_MACROS_STOP;` | stops CW text the radio is sending |
  | `CW_TERMINAL` | `CW_TERMINAL:transceiver,state;` | terminal mode: the radio stays in transmit after CW text |
  | `CW_MACROS` | `CW_MACROS:transceiver,text;` | CW text sent by the radio's own keyer, for example `<RIGTCI:CW_MACROS:0,TU 599;>` |
  | `CW_MSG` | `CW_MSG:transceiver,prefix,callsign,suffix;` | prefix, callsign and suffix, joined with spaces by the radio; prefix `_` = none |

  `TRX`, `TUNE` and a `KEYER` press stay on until a button sends the same
  command with `false`: make them in pairs, for example `TUNE ON`
  (`<RIGTCI:TUNE:0,true;>`) and `TUNE OFF` (`<RIGTCI:TUNE:0,false;>`).
  fldigi's own T/R button does not show a transmit started this way: fldigi
  does not follow the radio's transmit reports.

  CW text (`CW_MACROS`, `CW_MSG`) may hold spaces, letters, digits and signs.
  `|SK|` joins letters into one sign and `<` lowers the speed (the
  specification's text rules; a `>` cannot be written, it ends the tag). The
  text is fixed: a tag cannot hold another tag such as `<CALL>`. These
  characters are refused: `:` `,` `;` (TCI uses them to separate commands and
  values; the specification writes them as `^` `~` `*`), and `^` `~` `*` `#`
  `%` `{` `}` and the backtick (a FLEX-8400 driven through AetherSDR keys
  nothing for them and, as the last character, or `{` anywhere, stays in
  transmit with no carrier). The one-value `CW_MSG:callsign;` (correcting a
  callsign not yet sent) is not allowed in a macro. For normal CW operating,
  fldigi's CW mode is the way to send; these commands are for the radio's own
  keyer.
- **Levels are whole numbers:** `VOLUME:-12;`, not `VOLUME:-12.5;`.

- **`VFO` and `MODULATION`** are useful for another receiver or VFO B. For fldigi's
  own receiver, the `<QSY:…>` and `<RIGMODE:…>` tags already work over TCI.
  The mode names are the radio's own (the list it sends when fldigi
  connects); fldigi checks only that the name is letters and digits.
- **`SPOT`** puts a callsign on the radio's panorama, for example
  `<RIGTCI:SPOT:RN6LHF,CW,7100000,16711680,ANY_TEXT;>` (the specification's
  example). All five values are needed. The callsign is the text written in
  the macro: a tag cannot hold another tag such as `<CALL>`.
- **Receiver numbers are sent as written,** if the radio has that receiver.
  TCI counts from 0: receiver 0 is RX1, receiver 1 is RX2. They do not follow
  the receiver chosen under **Rig Control → TCI → Rig**. A receiver or
  transceiver number at or above the radio's count is refused. fldigi takes
  the count the radio sends when fldigi connects, raises it when a frequency
  or mode report arrives for a higher receiver, and does not lower it until
  fldigi connects again.
- **The command is sent when the macro button is clicked.** The queued forms
  other rig tags have, `<!RIGTCI:…>` and `<@RIGTCI:…>`, are refused with a
  message.
- **Every outcome shows in the receive pane:** `RIGTCI sending: <command>` when
  the command is handed to the TCI connection, or the reason nothing was sent.
- **If a command is refused, nothing is sent.** That happens for any other
  command, a read form (such as `VOLUME;`), a value outside the range above,
  a level with a decimal point, a receiver the radio does not have, more than
  one command, a missing final `;`, or when TCI is not connected or its
  connection has just closed. A refusal also goes to the status bar
  (visible when the VU meter is hidden).
- **A `>` inside the tag ends it:** fldigi's macro tags end at the first `>`,
  so the rest of the command is left in the macro text. The refusal says so.
- **Event log:** the same lines are logged under the **Rig i/o** source in
  **Help → Event log** (tick **Rig i/o**; it is off by default). Commands still
  waiting to be sent when a TCI connection closes are logged there as
  "not sent".
- **Testing a TCI server: `RIGTCI_SEND_AS_WRITTEN=1`.** When fldigi is started
  with this environment variable (for example `RIGTCI_SEND_AS_WRITTEN=1 fldigi`
  on Linux or macOS), a tag is sent as written whenever TCI is connected and
  the tag holds one command ending in `;`. The command itself is not checked
  (the list, the values, the receiver count, spaces), so any command can be
  sent, including commands that make the radio transmit: use it only for
  testing, into a dummy load. The queued forms stay refused. The first tag
  shows a line saying the mode is on; each send shows
  `RIGTCI sending as written: <command>`, and when the normal checks would
  refuse the command, the reason follows. It is not a saved setting: started
  without the variable, fldigi checks every tag.

## CW through the TCI server's keyer (experimental)

In CW, fldigi can send its transmit text to the TCI server's own CW keyer, and
the radio keys the Morse, instead of fldigi making CW audio and sending it as
TCI transmit audio ([#27](https://github.com/K5PTB/fldigi/issues/27)).

Tick **TCI** under **Configure → Modem → CW → CAT/TCI keying**, with TCI rig
control on (**Rig Control → TCI**). Untick it and CW over TCI works as before.
flrig DTR/RTS keying, a WinKeyer or nanoIO still come first; fldigi then shows
"TCI keyer not used: …" once per over.

| fldigi sends (TCI 2.1) | When |
|---|---|
| `CW_MACROS:<rx>,<text>;` | the over's text, one word ahead of what the radio is keying |
| `CW_MACROS_STOP;` | Esc, the T/R button, an abort (Esc twice) or closing fldigi, while the radio still has text from the over |
| `CW_MACROS_SPEED:<wpm>;` | when you change fldigi's WPM (1–60, the TCI 2.1 range) |
| `CW_MACROS_SPEED;` | at the start of each over, and after fldigi sets the speed |

- **Typing live:** a word goes to the radio when you type the space after it,
  or press Ctrl+R. Nothing is heard while a word is unfinished. You can type
  ahead: fldigi keeps one word queued ahead of the radio.
- **Type first, then send:** type the text while on receive, then press T/R
  (Ctrl+T) and Ctrl+R. The whole text goes in one over, and fldigi returns to
  receive when the radio has finished. A macro with `<TX>` … `<RX>` does the
  same in one click.
- **Text:** written as TCI 2.1 writes CW text (section 3.2.1, "CW macro"): `:`
  `,` `;` become `^` `~` `*`, and fldigi's prosign characters (**Configure →
  Modem → CW → Prosigns**) become `|BT|` `|AA|` `|AS|` `|AR|` `|SK|` `|KN|`
  `|INT|` `|HM|` `|VE|`. fldigi refuses no character: what a radio cannot key is
  for the server to handle.
- **Word gaps:** no send starts or ends with a space. A server may drop the
  spaces at the edges of a command (AetherSDR does), and the word gap with them,
  so fldigi holds back a word's last letter until the next word has begun. When
  the radio is about to run out of text, fldigi sends the finished word without
  its gap and waits a word gap (at least 0.3 s) before the next one, so the radio
  pauses between the two words.
- **PTT and audio:** fldigi sends no `TRX` in such an over; the server's keyer
  keys and unkeys the radio. Tune still keys with `TRX`. Transmit audio (pretone,
  RSID, CW ID) is not sent; fldigi says so once per over.
- **Speed:** fldigi's WPM follows the server's `CW_MACROS_SPEED` (shown in the
  status bar), so a speed changed on the radio side appears in fldigi by the
  next over.
- **Echo:** the receive pane echoes each character after its Morse length at
  fldigi's WPM. The radio times the real Morse, so the echo can run slightly
  ahead of the air. `^r` clears the transmit pane when fldigi reads it, about one
  word before the radio has keyed it.
- **Backspace:** takes back a character fldigi has read but not yet sent to the
  radio (it reads up to a word ahead). Once the radio has it, a line says the
  Backspace came too late. Other control characters are not sent; a line names
  each.
- **Transmit slice:** fldigi names its own receiver in `CW_MACROS`, as TCI 2.1
  defines. A server that keys its transmit slice instead sends the CW on that
  slice's frequency, so make fldigi's receiver the transmit slice before you
  send. fldigi cannot check this: TCI 2.1's `tx_enable` says whether a receiver
  may transmit, not which one does.
- **No TCI connection:** the over ends with a line naming the text not sent.

What AetherSDR (main, December 2026) does with these commands, measured with a
FLEX-8400 into a dummy load: `|SK|` and `|KN|` are keyed as two separate letters;
a space at the end of the text is dropped; on a FLEX radio the macro speed is
also the paddle speed. From AetherSDR's source: a space at the start of the text
is dropped too, `CW_MACROS_STOP` clears the CW text of every TCI client, and the
receiver number in `CW_MACROS` is checked but not used to pick the slice, so the
CW goes out on the radio's transmit slice.
AetherSDR's demo radio has no CW keyer and refuses the text. Not yet tried with
ExpertSDR3 / SunSDR.

## Reporting TCI issues — your help is appreciated

TCI support here is new and under active testing. **The intent is to contribute
it upstream to fldigi once it has been sufficiently tested.** If you find any
issues associated with TCI, please
[**open an issue**](https://github.com/K5PTB/fldigi/issues) on this repo —
reports from real-world use across different radios and platforms are exactly
what get this feature ready for upstream. Your help would be appreciated.

## About this fork

Based on fldigi **4.2.13**. The only addition is the TCI feature; non-TCI
behavior is unchanged. For the full
list of modes, features, and documentation, see the upstream project:

- Upstream source: <https://sourceforge.net/projects/fldigi/>
- Documentation: <http://www.w1hkj.org/>
