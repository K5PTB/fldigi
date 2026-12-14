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

- **`VFO` and `MODULATION`** are useful for another receiver or VFO B. For fldigi's
  own receiver, the `<QSY:…>` and `<RIGMODE:…>` tags already work over TCI.
  The mode names are the radio's own (the list it sends when fldigi
  connects); fldigi checks only that the name is letters and digits.
- **`SPOT`** puts a callsign on the radio's panorama, for example
  `<RIGTCI:SPOT:RN6LHF,CW,7100000,16711680,ANY_TEXT;>` (the specification's
  example). All five values are needed. The callsign is the text written in
  the macro: a tag cannot hold another tag such as `<CALL>`.
- **Receiver numbers are sent as written.** TCI counts from 0: receiver 0 is
  RX1, receiver 1 is RX2. They do not follow the receiver chosen under
  **Rig Control → TCI → Rig**.
- **The command is sent when the macro button is clicked.**
- **If a command is refused, nothing is sent.** That happens for any other
  command, a read form (such as `VOLUME;`), a value outside the range above,
  more than one command, a missing final `;`, or when TCI is not connected.
  The reason is shown in the receive pane and the status bar, and logged under
  **Rig control** in **Help → Event log**.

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
