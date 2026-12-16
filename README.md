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
