# 🎹 S-MU2000-RU

**Yamaha MU2000 Software Tone Generator with Full Russian Interface**

[![Русский](https://img.shields.io/badge/Language-Русский-blue?style=flat-square)](README.md)
[![Japanese](https://img.shields.io/badge/Language-日本語-blue?style=flat-square)](README.ja.md)
[![Web Demo](https://img.shields.io/badge/Web_Demo-Launch_in_Browser-success?style=flat-square)](https://kobanoff.github.io/S-MU2000-RU/)
[![Releases](https://img.shields.io/badge/Download-Releases_(Win_%7C_macOS_%7C_Linux)-orange?style=flat-square)](https://github.com/KobanOff/S-MU2000-RU/releases)
[![Formats](https://img.shields.io/badge/Formats-Standalone_%7C_VST3_%7C_CLAP_%7C_AU-purple?style=flat-square)](#daw-usage)

---

**S-MU2000-RU** is a software synthesizer that accurately emulates the **Yamaha MU2000** hardware tone generator and runs its original firmware unmodified. It works both as a standalone desktop application and as a DAW plugin (`VST3`, `CLAP`, `Audio Unit`), featuring an interactive front panel with LCD display and an integrated editor for mouse and keyboard control.

> *Unofficial open-source project, not affiliated with Yamaha Corporation. Upstream development takes place at [tarboh/S-MU2000](https://github.com/tarboh/S-MU2000) (X/Twitter hashtag: `#S_MU2000`). Yamaha, MU2000, and XG are trademarks of Yamaha Corporation.*

### 🚀 Quick Start

* 📥 **[Download prebuilt binaries for Windows, macOS, and Linux (Releases)](https://github.com/KobanOff/S-MU2000-RU/releases)**
* 🌐 **[Try it directly in your browser (WebAssembly)](https://kobanoff.github.io/S-MU2000-RU/)** *(requires ROM files dumped from your MU2000)*

![S-MU2000-RU Screenshot](doc/mu_screenshot.png)

---

## 🆕 What's New and Fixed in S-MU2000-RU

Compared to the upstream repository, this fork includes the following enhancements and fixes:

* **Full Russian UI Localization (`locale/ru/`):** translated all tabs, menus, settings dialogs, part editor, effects, and tooltips.
* **Enhanced Built-in MIDI Player:**
  * **"Format" Column:** accurate automatic detection of the 4 standard Yamaha MU2000 modes (`GM`, `GM2`, `GS`, `XG`) via `SysEx` messages and bank select (`CC#0`), verified against Yamaha hardware behavior.
  * **Playlist Sorting:** sort tracks by index (`#`), song title, format, and duration.
  * **Resizable Columns:** freely adjust playlist table column widths to fit window size and long track titles.
  * **Cyrillic Support in MIDI Tags:** proper decoding and display of `Windows-1251` and `UTF-8` track metadata without garbled characters.
* **Layout & Build Fixes:** resolved overlapping long Russian labels on the front panel and configured automated release builds for Windows, macOS, and Linux.

| Front Panel | Part & Voice List | Resizable Columns |
|:---:|:---:|:---:|
| ![Panel](doc/ru_panel.png) | ![List](doc/ru_list.png) | ![Resizable Columns](doc/ru_player.png) |

| Sort by Name | Sort by Format | Sort by Duration |
|:---:|:---:|:---:|
| ![Sort by Name](doc/ru_sort_name.png) | ![Sort by Format](doc/ru_sort_format.png) | ![Sort by Duration](doc/ru_sort_duration.png) |

---

## ⚠️ Important: No ROM Files Are Distributed

**This repository contains only the emulator source code and ROM dumping utilities.**
No Yamaha firmware or wave ROM files are included in the repository or releases. Each user must **dump the ROM files from their own MU2000 hardware unit**.

Please follow these rules:
* ❌ Do not upload wave ROM or program ROM dumps to GitHub or elsewhere.
* ❌ Do not attach ROM images to `Issues`, `Pull Requests`, `Discussions`, or `Releases` (use hashes, logs, MIDI, or audio recordings for bug reports).
* ❌ Do not distribute modified firmware or custom `.ydl` files.
* ✅ Download the official Yamaha firmware updater (`mu2r1_uw.zip`) only from Yamaha's official website.

---

## ✨ Sound Accuracy & Performance

The original firmware runs unmodified, receives MIDI messages, and generates audio. Sound accuracy was verified by recording a real MU2000 via digital **S/PDIF** output and comparing 1/3-octave spectral bands:

* **XG & GM Voices:** tested all 128 GM voices and 1,225 XG voices (at C2, C4, C6). At C4, **1,109 out of 1,225 voices** match the hardware within **1.5 dB** (60 of the remaining 116 show the same variance between repeated recordings of the same physical unit).
* **Performance Mode:** all 100 performances tested — average deviation is **0.61 dB** (unit-to-unit hardware variance is 0.22 dB).
* **Complete Effects & Voice Architecture:** all system reverb/chorus algorithms, `Variation` send mode, controllers, per-drum `NRPN`, multi-band `Multi EQ`, and 128-voice polyphony voice stealing.
* **SH2 & MEG JIT Recompiler:** compiles CPU and DSP code to native machine instructions (`x86-64` and `arm64`). On a dense 16-part continuous test track, CPU load is roughly **22%** of real time (Ryzen 7 9700X).

See [doc/design.md](doc/design.md) for architecture details and [doc/todo.md](doc/todo.md) for current tasks.

---

## 💾 Preparing ROM Files

**ROM files are not included.** Detailed instructions and dumping tools are available in **[doc/dump/](doc/dump/)**.

Place your dumped files in the `rom` (or `roms`) folder:

| File | Description |
|------|-------------|
| `mu2000_flash.bin` | 4 MB — Program ROM (unit firmware) |
| `dump/xv364a0.ic49` + 3 more files | 32 MB (8 MB × 4) — Wave ROM (sample memory) |
| `standin/sin-table.bin` | 64 KB — Sine lookup table for MEG |

---

## 🎹 DAW Usage

Installation and setup guide: **[doc/vst3.en.md](doc/vst3.en.md)** (also see notes for [Reason](doc/reason.md) and [Cakewalk Sonar](doc/sonar.md)).

* **VST3 (Windows, macOS, Linux):** supports 4 MIDI input buses (Ports A–D, 64 parts), `IUnitInfo` program selection, project state saving, and full parameter automation ([doc/automation.md](doc/automation.md)).
* **CLAP (Windows, Linux, macOS):** supports 4 MIDI ports (A–D) and full automation.
* **Audio Unit / AUv2 (macOS):** universal binary (`Apple Silicon` & `Intel`), requires **macOS 11 Big Sur or later** ([doc/porting-macos.md](doc/porting-macos.md)).

---

## 📜 Credits & Licenses

Core chip emulation is **based on MAME** (`0.289`) under the **BSD-3-Clause** license (`src/mame/sound/swp30.*`, `src/mame/cpu/sh*`, `src/mame/machine/sci4.*`, `src/mame/video/hd44780.*`, `src/mame/ymmu2000.cpp`), with front-panel artwork by hap and Felipe Sanches (`CC0-1.0`). Original **S-MU2000** code is licensed under **BSD-3-Clause** (see [LICENSE](LICENSE) and [NOTICE.txt](NOTICE.txt)).
