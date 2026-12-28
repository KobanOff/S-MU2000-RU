# 🎹 S-MU2000-RU

**Software Yamaha MU2000 Tone Generator with Full Russian Interface**

[![Russian](https://img.shields.io/badge/Language-Русский-blue?style=flat-square)](README.md)
[![Japanese](https://img.shields.io/badge/Language-日本語-blue?style=flat-square)](README.ja.md)
[![Web Demo](https://img.shields.io/badge/Web_Demo-Launch_in_Browser-success?style=flat-square)](https://kobanoff.github.io/S-MU2000-RU/)
[![Releases](https://img.shields.io/badge/Download-Releases_(Win_%7C_macOS_%7C_Linux)-orange?style=flat-square)](https://github.com/KobanOff/S-MU2000-RU/releases)
[![Formats](https://img.shields.io/badge/Formats-Standalone_%7C_VST3_%7C_CLAP_%7C_AU-purple?style=flat-square)](#daw-integration)

---

**S-MU2000-RU** is a software synthesizer that accurately recreates the hardware **Yamaha MU2000** tone generator and runs its original firmware unmodified. It works both as a standalone application and as a DAW plugin (`VST3`, `CLAP`, `Audio Unit`), featuring an interactive front panel with an LCD display and a built-in editor for mouse and keyboard control.

> *Unofficial open-source project not affiliated with Yamaha Corporation. Upstream project is developed at [tarboh/S-MU2000](https://github.com/tarboh/S-MU2000) (X/Twitter tag: `#S_MU2000`). Yamaha, MU2000, and XG are trademarks of Yamaha Corporation.*

### 🚀 Quick Start

* 📥 **[Download prebuilt binaries for Windows, macOS, and Linux (Releases)](https://github.com/KobanOff/S-MU2000-RU/releases)**
* 🌐 **[Try directly in your browser (WebAssembly)](https://kobanoff.github.io/S-MU2000-RU/)** *(requires ROM files dumped from your MU2000)*

---

## 🆕 What's New & Fixed in S-MU2000-RU

Compared to the upstream project, this fork adds and improves the following features:

* **Full Russian UI Localization (`locale/ru/`):** translated all tabs, menus, settings windows, part editor, effects, and tooltips.
* **Enhanced Built-in MIDI Player:**
  * **"Format" Column:** accurate automatic detection of the 4 standard Yamaha MU2000 modes (`GM`, `GM2`, `GS`, `XG`) via `SysEx` messages and bank select (`CC#0`), verified against Yamaha hardware behavior.
  * **Playlist Sorting:** sort tracks by index (`#`), title, format, and duration.
  * **Resizable Columns:** freely adjust column widths in the playlist table to fit long track titles.
  * **Cyrillic Support in MIDI Tags:** proper rendering of `Windows-1251` and `UTF-8` track titles and metadata without garbled characters.
* **Layout & Build Fixes:** fixed visual overlaps of long localized labels on the control panel and configured automated release builds for Windows, macOS, and Linux.

| Front Panel | Parts & Voices List | Resizable Columns |
| :---: | :---: | :---: |
| ![Panel](doc/ru_panel.png) | ![List](doc/ru_list.png) | ![Resizable Columns](doc/ru_player.png) |

| Sort by Name | Sort by Format | Sort by Duration |
| :---: | :---: | :---: |
| ![Sort by Name](doc/ru_sort_name.png) | ![Sort by Format](doc/ru_sort_format.png) | ![Sort by Duration](doc/ru_sort_duration.png) |

---

## ⚠️ Important Rule: ROM Files Are Not Distributed

**This repository distributes only the emulator source code and utilities for dumping your own ROMs.**
Neither the repository nor the Releases section contains or will ever contain Yamaha firmware or wave ROM files. Each user must **dump the ROM files from their own Yamaha MU2000 hardware**.

Please follow these rules:
* ❌ Do not upload wave ROM or program ROM dumps to GitHub or any other site.
* ❌ Do not attach ROM images to `Issues`, `Pull Requests`, `Discussions`, or `Releases` (use hashes, logs, MIDI, and audio recordings for bug reports).
* ❌ Do not distribute modified firmware or custom `.ydl` files.
* ✅ Download the official Yamaha update (`mu2r1_uw.zip`) only from the official Yamaha website.

---

## ✨ Sound Accuracy & Performance

The original firmware runs as-is, receives MIDI messages, and generates audio. Emulation quality has been verified by recording a real MU2000 unit via digital **S/PDIF** output and comparing 1/3-octave spectral bands:

* **XG & GM Voices:** tested 128 GM voices and 1,225 XG voices (at notes C2, C4, C6). At C4, **1,109 out of 1,225 voices** match the real hardware within **1.5 dB** (60 of the remaining 116 voices show the same variance across repeated recordings of the same physical unit).
* **Performance Mode:** all 100 performances tested with an average difference of **0.61 dB** (unit-to-unit variance between two real devices is 0.22 dB).
* **Full Effects & Voice Architecture:** all system Reverb and Chorus algorithms, send-mode `Variation` block, controllers, drum `NRPN` parameters, multi-band `Multi EQ`, and 128-voice polyphony *voice stealing*.
* **JIT Compiler (SH2 & MEG):** translates CPU and DSP code into native machine instructions (`x86-64` and `arm64`). On a dense stress-test song with all 16 parts playing continuously, CPU load is ~**22%** of real time (Ryzen 7 9700X).

Architecture details are documented in [doc/design.md](doc/design.md), and the roadmap is in [doc/todo.md](doc/todo.md).

---

## 🎛 How It Differs from MAME

The software emulates the Yamaha MU2000 hardware (**SH7043** CPU + dual **SWP30** sound chips) and executes the stock firmware unmodified.

Unlike **MAME**, which is tied to its own internal clock and accumulates drift when driven by an external sequencer, **S-MU2000** runs directly off the host audio buffer (DAW or sound card) for minimal latency and rock-solid timing.

---

## 💾 Preparing ROM Files

**ROM files are not included.** Detailed dumping instructions and utilities are available in **[doc/dump/](doc/dump/)**.

Place the dumped files into a `rom` (or `roms`) directory:

| File | Description |
|------|-------------|
| `mu2000_flash.bin` | 4 MB — Program ROM (module firmware) |
| `dump/xv364a0.ic49` + 3 more files | 32 MB (8 MB × 4) — Wave ROM (sample memory) |
| `standin/sin-table.bin` | 64 KB — Sine lookup table for the MEG block |

**How ROMs are located:**
When launching `gui` without arguments, it automatically searches standard paths (`S_MU2000_ROMS` environment variable, `roms` folder in your config directory or next to the executable). If not found, a folder picker dialog opens and saves your selection to `roms.txt` for both `gui` and plugins.

---

## 📖 Getting Started & Command Line

User manual: **[doc/manual.en.md](doc/manual.en.md)** (Russian manual: **[doc/manual.ru.md](doc/manual.ru.md)**).

```text
build/gui.exe    <rom_dir> [--midi N] [--midi-b/-c/-d N]  Launch with front panel UI
                 [--host-midi]                      Use DIN ports (A & B) instead of USB
                 [--play song.mid]                  Play a MIDI file on startup
                 [--exclusive] [--audio name] [--latency ms]  Audio output settings
                 [--editor] [--list-window]         Open PC editor / part list windows
                 [--factory] [--nomidi] [--fast-midi]
build/gui.exe    <rom_dir> --lcd                    LCD-only mode
build/gui.exe    --list                             List available MIDI and audio devices
build/live.exe   <rom_dir> [--midi N] [--fast-midi] Real-time headless MIDI playback
build/render.exe <rom_dir> <MIDI> <out.wav> [sec]   Fast offline MIDI-to-WAV rendering
```

---

## 🎹 DAW Integration

Setup guide: **[doc/vst3.en.md](doc/vst3.en.md)** (specific notes for [Reason](doc/reason.md) and [Cakewalk Sonar](doc/sonar.md)).

* **VST3 (Windows, macOS, Linux):** supports 4 MIDI buses (Ports A–D, 64 parts), `IUnitInfo` patch selection, state saving, and parameter automation ([doc/automation.md](doc/automation.md)).
* **CLAP (Windows, Linux, macOS):** supports 4 MIDI ports (A–D) and full automation.
* **Audio Unit / AUv2 (macOS):** universal binary (`Apple Silicon` + `Intel`), requires **macOS 11 Big Sur or later**.

---

## 🌍 Localization & License

UI strings are stored in JSON files under **[locale/](locale/)** (full Russian translation is located in **[locale/ru/](locale/ru/)**).

* Hardware emulation modules (`src/mame/`) are derived from **MAME** (`0.289`) under the **BSD-3-Clause** license.
* Original **S-MU2000** code is licensed under **BSD-3-Clause** (see [LICENSE](LICENSE) and [NOTICE.txt](NOTICE.txt)).
