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
