# 🎹 S-MU2000-RU

**Yamaha MU2000 Software Tone Generator with Full Russian Localization & Enhanced MIDI Player**

[![Русский](https://img.shields.io/badge/Language-Русский-blue?style=flat-square)](README.md)
[![Japanese](https://img.shields.io/badge/Language-日本語-blue?style=flat-square)](README.ja.md)
[![Web Demo](https://img.shields.io/badge/Web_Demo-Try_in_Browser-success?style=flat-square)](https://kobanoff.github.io/S-MU2000-RU/)
[![Releases](https://img.shields.io/badge/Download-Releases_(Win_%7C_macOS_%7C_Linux)-orange?style=flat-square)](https://github.com/KobanOff/S-MU2000-RU/releases)
[![Formats](https://img.shields.io/badge/Formats-Standalone_%7C_VST3_%7C_CLAP_%7C_AU-purple?style=flat-square)](#using-in-a-daw)

---

**S-MU2000-RU** is an open-source software tone generator that accurately emulates the **Yamaha MU2000** hardware sound module and runs its original firmware unmodified. Available as a Standalone application and as `VST3`, `CLAP`, and `Audio Unit` plugins, it features an interactive front panel with LCD display and a built-in PC editor for mouse and keyboard control.

> *Unofficial open-source project not affiliated with Yamaha Corporation. Upstream development takes place at [tarboh/S-MU2000](https://github.com/tarboh/S-MU2000) (X/Twitter hashtag: `#S_MU2000`). Yamaha, MU2000, and XG are trademarks of Yamaha Corporation.*

### 🚀 Quick Start

* 📥 **[Download Prebuilt Binaries for Windows, macOS, and Linux (Releases)](https://github.com/KobanOff/S-MU2000-RU/releases)**
* 🌐 **[Try Directly in Your Browser (WebAssembly)](https://kobanoff.github.io/S-MU2000-RU/)** *(requires ROM files dumped from your MU2000)*

![S-MU2000 Screenshot](doc/mu_screenshot.png)

---

## 🆕 What's New & Fixed in S-MU2000-RU

Compared to the upstream project, this fork adds and refines the following features:

* **Full Russian UI Localization (`locale/ru/`):** Complete translation of all tabs, menus, settings windows, part editor, effects, and tooltips (with English and other languages selectable in Settings).
* **Enhanced Built-in MIDI Player:**
  * **Format Detection Column:** Automatic detection of the four standard Yamaha MU2000 modes (**`GM`**, **`GM2`**, **`GS`**, **`XG`**) via System Exclusive (`SysEx`) messages and Bank Select (`CC#0`), verified against Yamaha hardware/software engines.
  * **Playlist Sorting:** Sort tracks by index (`#`), title, format, or duration.
  * **Cyrillic Metadata Support:** Proper rendering of track titles encoded in `Windows-1251` and `UTF-8`.
  * **Duplicate Filtering:** Prevents adding duplicate files to the playlist.
* **UI Layout & Release Builds:** Fixed text clipping/overlapping on localized controls and configured automated release builds for Windows, macOS, and Linux.

| Front Panel | Part & Voice List | MIDI Player with Formats |
|:---:|:---:|:---:|
| ![Panel](doc/ru_panel.png) | ![List](doc/ru_list.png) | ![Player](doc/ru_player.png) |

---

## ⚠️ Important: ROM Files Are Not Included

**This repository distributes only the emulator source code and utilities to dump your own ROMs.**
Neither this repository nor the Releases section contains Yamaha firmware or wave ROM images. To run the synthesizer, each user must **extract the ROM files from their own Yamaha MU2000 hardware unit**.

Please follow these rules:
* ❌ Do not upload wave ROM or program ROM dumps to GitHub or any other hosting platform.
* ❌ Do not attach ROM images in `Issues`, `Pull Requests`, `Discussions`, or `Releases` (use hashes, logs, MIDI files, and audio recordings for bug reports).
* ❌ Do not distribute modified firmware or custom `.ydl` files.
* ✅ Download the official Yamaha firmware updater (`mu2r1_uw.zip`) exclusively from Yamaha's official website.

---

## ✨ Sound Accuracy & Performance

The original firmware runs unmodified, receives MIDI messages, and synthesizes audio. Emulation accuracy was verified by recording a real MU2000 hardware unit via its **S/PDIF** digital output and performing 1/3-octave spectral comparisons:

* **XG & GM Voices:** All 128 GM voices and 1,225 XG voices were tested (on notes C2, C4, C6). At C4, **1,109 out of 1,225 voices** match the hardware within **1.5 dB** (60 of the remaining 116 exhibit the same variance across repeated recordings of the same physical unit).
* **Performance Mode:** All 100 performances were tested with an average difference of **0.61 dB** (unit-to-unit hardware variance is 0.22 dB).
* **Complete Effects & Voice Architecture:** All system Reverb and Chorus algorithms, send-mode `Variation` block, controllers, drum-level `NRPN`, multi-band `Multi EQ`, and 128-voice polyphony voice-stealing algorithms.
* **SH2 & MEG JIT Compiler:** Translates CPU and DSP code into native machine instructions (`x86-64` and `arm64`). On a dense stress-test song with all 16 parts sounding continuously, CPU load is roughly **22%** of real time (Ryzen 7 9700X).

Architecture details are documented in [doc/design.md](doc/design.md), and current tasks are tracked in [doc/todo.md](doc/todo.md).

---

## 🎛 How It Differs from MAME

The software emulates the Yamaha MU2000 hardware (**SH7043** CPU + dual **SWP30** tone generator chips) and executes the stock firmware as-is.

Unlike **MAME**, which relies on its own internal scheduler and accumulates timing drift when driven by an external sequencer, **S-MU2000** runs directly off the host (DAW) or audio device buffer—ensuring minimal latency and rock-solid timing.

---

## 💾 Preparing ROM Files

**ROM files are not bundled.** Detailed dumping guides and tools are located in **[doc/dump/](doc/dump/)**.

Place the extracted files into a `rom` (or `roms`) folder:

| File | Description |
|------|-------------|
| `mu2000_flash.bin` | 4 MB — Program ROM (unit firmware) |
| `dump/xv364a0.ic49` + 3 more files | 32 MB (8 MB × 4) — Wave ROM (sample memory) |
| `standin/sin-table.bin` | 64 KB — Sine lookup table for the MEG DSP |

**ROM Search Paths:**
When launching the GUI (`gui`) without arguments, it automatically checks standard locations (`S_MU2000_ROMS` environment variable, `roms` inside the user config directory, or next to the executable). If not found, a folder picker opens and saves the path to `roms.txt`, which is then shared across `gui` and all plugins.

**How to Obtain the Files:**
* **Program ROM (`mu2000_flash.bin`):** No hardware dumping required—it is extracted from Yamaha's official updater (`mu2r1_uw.zip`), which contains standard firmware SysEx messages. The resulting file matches the MAME SHA1 hash byte-for-byte.
* **Wave ROM via USB (~36 minutes):** Requires no disassembly or MIDI interface. A temporary dumper loads into firmware RAM, reads the Wave ROM directly through the SWP30 chip, and streams it over USB without touching the bootloader.
* **Wave ROM without Firmware Changes (~4 hours via MIDI):** The browser-based [mu-wave-romdumper](https://shingo45endo.github.io/mu-wave-romdumper/) by `shingo45endo` dumps the memory using standard SysEx requests (requires MIDI In/Out).

---

## 📖 Getting Started & Command Line

User manual: **[doc/manual.en.md](doc/manual.en.md)** (Russian manual: **[doc/manual.ru.md](doc/manual.ru.md)**).

### Command-Line Utilities

```text
build/gui.exe    <rom_dir> [--midi num] [--midi-b/-c/-d num]  Launch with interactive front panel
                 [--host-midi]                      Use DIN ports (A & B) instead of USB
                 [--play song.mid]                  Play a MIDI file
                 [--exclusive] [--audio name] [--latency ms]  Audio output settings
                 [--editor] [--list-window]         Open PC editor / part list windows at startup
                 [--factory] [--nomidi] [--fast-midi]
build/gui.exe    <rom_dir> --lcd                    LCD-only compact mode
build/gui.exe    --list                             List available MIDI and audio devices
build/live.exe   <rom_dir> [--midi num] [--fast-midi]  Headless real-time MIDI playback
build/render.exe <rom_dir> <MIDI> <out.wav> [sec]   Offline fast MIDI-to-WAV rendering
                 [--reset gm|gs|xg] [--usb] [--fast-midi]
                 [--card image.img] [--adc-in input.wav]
                 [--sample-rate Hz] [--bit-depth 8|16|24|32] [--gain x] [--normalize]
build/panel.exe  <rom_dir> [--keys "play,edit"] [--list]  Control panel buttons from CLI
build/boot.exe   <rom_dir> [cycles]                 Verify firmware boot sequence
build/statetest.exe <rom_dir> [MIDI]                Test save/restore state serialization
build/blocktime.exe <rom> <MIDI> <frames> [sec] [runs]  Benchmark audio block processing time
build/midisend.exe <MIDI_file> [--port num]         Stream MIDI to physical hardware
build/rec.exe    <num> <wav> <sec> [--send <num> <MIDI>]  Record reference audio from hardware
```

### Key Features

* **4 Independent MIDI Ports (A–D, up to 64 parts):** Defaults to USB mode (`HOST SELECT = USB`), or switches to DIN mode (Ports A & B, 32 parts) with `--host-midi`. Configure ports on the fly by clicking the `MIDI IN A` jack or via right-click → *Settings → MIDI*.
* **3 Display Modes ([doc/gui.en.md](doc/gui.en.md)):**
  * **Panel** — Realistic front panel with LCD screen, 35 buttons, and data dial (customizable via `panel.txt`, see [doc/panel-editing.md](doc/panel-editing.md)).
  * **Editor** — SOL2-style PC editor (filter, EG envelopes, effect sends, and per-part voice selection).
  * **Effects** — Reverb, Chorus, Variation, and dual Insertion effect editors ([doc/effects.md](doc/effects.md)).
* **Non-Volatile Memory (NVRAM):** *Utility* settings and master volume persist across sessions in `%LOCALAPPDATA%\S-MU2000\nvram\`. Reset via `--factory` or *Factory reset* under the `POWER` menu.
* **SmartMedia & A/D INPUT:** Supports virtual SmartMedia cards and external audio input sampling.
* **High-Precision Resampling:** Converts internal 44,100 Hz audio to 48,000 Hz using a custom `sinc` resampler without OS mixer artifacts.

---

## 🎹 Using in a DAW

DAW setup guide: **[doc/vst3.en.md](doc/vst3.en.md)** (see also notes for [Reason](doc/reason.md) and [Cakewalk Sonar](doc/sonar.md)).

### VST3 (Windows, macOS, Linux)
* Install to `%LOCALAPPDATA%\Programs\Common\VST3` or `C:\Program Files\Common Files\VST3`.
* Specify your ROM folder path in `Contents/Resources/roms.txt` inside the bundle or in `%LOCALAPPDATA%\S-MU2000\roms.txt`.
* Supports 4 MIDI input buses (Ports A–D, 64 parts), `IUnitInfo` preset browsing (Cubase, etc.), DAW project state saving, and **parameter automation** (volume, filter, EG, EQs — see [doc/automation.md](doc/automation.md)).

```bash
make vst3             # Build bundle at build/S-MU2000.vst3/
make install-vst3     # Install to system VST3 folder
make probe            # Verify plugin loading and audio output without a DAW
```

### CLAP (Windows, Linux, macOS)
* Install to `C:\Program Files\Common Files\CLAP` or `%LOCALAPPDATA%\Programs\Common\CLAP`.
* Supports 4 MIDI ports (A–D) and full parameter automation.

```bash
make clap             # Build build/S-MU2000.clap
make install-clap     # Install to CLAP folder
```

### Audio Unit / AUv2 (macOS)
* Universal binary (`Apple Silicon` and `Intel`). Release builds require **macOS 11 Big Sur or later** (see [doc/porting-macos.md](doc/porting-macos.md)).

---

## ⚙️ Settings & Low Latency

Open **Settings** from the toolbar, right-click context menu, or `--settings`:

* **General:** UI language selection (English, Japanese, Russian, etc.).
* **Audio:** Audio device and backend selection (`WASAPI`, `CoreAudio`, `ALSA`; optional `ASIO` via `make ASIO=1`), sample rate, buffer size, latency, DC filter, and peak limiter.
* **Emulation:** Native C++ effects, firmware bypass, and dense MIDI stream optimization.

### Round-Trip Latency Benchmarks (MIDI In to Audio Out)

| Audio Output Mode | Before | After |
|-------------------|--------|-------|
| **Exclusive Mode (`--exclusive`)** | 117 ms | **16 ms** |
| **Shared Mode** | ~110 ms | **50 ms** |

**Tips for Lowest Latency on Windows:**
1. Use exclusive mode **`--exclusive --latency 10`** (buffer latency is just **11.6 ms** at 512 frames). Shared mode is limited to ~38 ms minimum by the Windows audio engine.
2. Target a specific device using **`--audio "Device Name"`** (run `--list` to view device names).
3. Set your sound card sample rate to **44,100 Hz** (matching the MU2000 native rate to bypass resampling) and lower buffer size to **256 samples**.

---

## 🛠 Building from Source

Requires a **C++20** compiler (`MinGW-w64 g++` on Windows, `Apple clang++` on macOS, `g++` on Linux).

### Building on Linux
> *Linux GUI, VST3, and CLAP support contributed by `spessasus` (PR #33). See [doc/linux.md](doc/linux.md) and [doc/porting-linux-gui.md](doc/porting-linux-gui.md).*

Install dependencies (Debian/Ubuntu or Arch Linux):

```bash
sudo apt install build-essential libasound2-dev libcairo2-dev libfontconfig-dev libsdl3-dev

# or on Arch Linux:
sudo pacman -Sy base-devel alsa-lib cairo fontconfig sdl3
```

Build and run:

```bash
make                                       # Build all tools, GUI, VST3, and CLAP into build-linux/
build-linux/gui roms                       # Launch with front panel (F2/F3 for editor windows)
make test                                  # Run regression tests (requires ROMs + numpy)
```

---

## 🌍 Localization

All UI strings, menus, tooltips, and settings are stored in plain JSON files under **[locale/](locale/)** (including the complete Russian translation in **[locale/ru/](locale/ru/)**). Translations can be edited without recompiling—see [locale/README.md](locale/README.md).

---

## 📜 Code Provenance & Licensing

Core chip emulation is **derived from MAME** (`0.289`). While MAME as a whole is GPL-licensed, every module used here is licensed under the permissive **BSD-3-Clause** license:

| Repository Module | Source & Authors |
|-------------------|------------------|
| `src/mame/sound/swp30.*` | MAME `src/devices/sound/swp30.*` — Olivier Galibert |
| `src/mame/cpu/sh*` | MAME `src/devices/cpu/sh/` — Olivier Galibert, David Haywood |
| `src/mame/machine/sci4.*` | MAME `src/devices/machine/sci4.*` |
| `src/mame/video/hd44780.*` | MAME `src/devices/video/hd44780.*` — Sandro Ronco |
| `src/mame/ymmu2000.cpp` | MAME `src/mame/yamaha/ymmu2000.cpp` |
| `art/mame/` | Front panel artwork — hap, Felipe Sanches (CC0-1.0) |

* **VST3** headers (`third_party/vst3/pluginterfaces`, Steinberg), **CLAP** headers (`third_party/clap`, Alexandre BIQUE), and **Dear ImGui** (`third_party/imgui`, Omar Cornut) are used under the **MIT** license.
* Original **S-MU2000** code is licensed under **BSD-3-Clause** (see [LICENSE](LICENSE) and [NOTICE.txt](NOTICE.txt)).

---

## 🤝 Upstream Contributions (MAME)

Hardware emulation bug fixes discovered while comparing S-MU2000 against a real MU2000 are regularly upstreamed to **MAME** (see [doc/upstream.md](doc/upstream.md)):

| Pull Request | Fix Description |
|--------------|-----------------|
| [mamedev/mame#16075](https://github.com/mamedev/mame/pull/16075) | Loop length mask and pitch clamping on long notes |
| [mamedev/mame#16115](https://github.com/mamedev/mame/pull/16115) | `iir2` register order and DPCM accumulation |
| [mamedev/mame#16140](https://github.com/mamedev/mame/pull/16140) | Reverb memory enable register readback |
| [mamedev/mame#16141](https://github.com/mamedev/mame/pull/16141) | MEG dynamic recompiler (DRC) discrepancy fixes |
| [mamedev/mame#16142](https://github.com/mamedev/mame/pull/16142) | Absolute addressing for MEG memory reads |
| [mamedev/mame#16143](https://github.com/mamedev/mame/pull/16143) | Sample interpolation order during reverse playback |
