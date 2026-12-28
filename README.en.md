# 🎹 S-MU2000-RU

**Software Yamaha MU2000 Tone Generator with Full Russian Interface**

[![Russian](https://img.shields.io/badge/Language-Русский-blue?style=flat-square)](README.md)
[![Japanese](https://img.shields.io/badge/Language-日本語-blue?style=flat-square)](README.ja.md)
[![Web Demo](https://img.shields.io/badge/Web_Demo-Run_in_Browser-success?style=flat-square)](https://kobanoff.github.io/S-MU2000-RU/)
[![Releases](https://img.shields.io/badge/Download-Releases_(Win_%7C_macOS_%7C_Linux)-orange?style=flat-square)](https://github.com/KobanOff/S-MU2000-RU/releases)
[![Formats](https://img.shields.io/badge/Formats-Standalone_%7C_VST3_%7C_CLAP_%7C_AU-purple?style=flat-square)](#using-in-a-daw)

---

**S-MU2000-RU** is a software synthesizer that accurately recreates the **Yamaha MU2000** hardware tone generator and runs its original firmware unmodified. It works as a standalone application and as a DAW plugin (`VST3`, `CLAP`, `Audio Unit`), featuring an interactive front panel with an LCD screen and a built-in PC editor for mouse and keyboard control.

> *Unofficial open-source project not affiliated with Yamaha Corporation. Upstream project is developed at [tarboh/S-MU2000](https://github.com/tarboh/S-MU2000) (hashtag `#S_MU2000`). Yamaha, MU2000, and XG are trademarks of Yamaha Corporation.*

### 🚀 Quick Start

* 📥 **[Download Ready-to-Use Builds for Windows, macOS, and Linux (Releases)](https://github.com/KobanOff/S-MU2000-RU/releases)**
* 🌐 **[Try Directly in Your Browser (WebAssembly)](https://kobanoff.github.io/S-MU2000-RU/)** *(requires ROM files dumped from your MU2000)*

![S-MU2000 Screenshot](doc/mu_screenshot.png)

---

## 🆕 What's New & Fixed in S-MU2000-RU

Compared to the upstream project, this fork adds and improves the following features:

* **Full Russian Localization (`locale/ru/`):** translated all tabs, menus, settings windows, part editor, effects, and tooltips.
* **Enhanced Built-in MIDI Player:**
  * **"Format" Column:** accurate automatic detection of the 4 standard Yamaha MU2000 modes (`GM`, `GM2`, `GS`, `XG`) via `SysEx` messages and `CC#0` bank selects, verified against Yamaha hardware behavior.
  * **Playlist Sorting:** sort tracks by index (`#`), song title, format, and duration.
  * **Resizable Columns:** freely adjust playlist column widths with the mouse.
  * **Cyrillic Support in MIDI Tags:** proper display of track titles encoded in `Windows-1251` and `UTF-8` without garbled text.
* **Layout & Build Fixes:** resolved visual overlaps of longer Russian labels on the front panel and configured automated release builds for Windows, macOS, and Linux.

| Front Panel | Part & Voice List | Resizable Columns |
|:---:|:---:|:---:|
| ![Panel](doc/ru_panel.png) | ![List](doc/ru_list.png) | ![Player](doc/ru_player.png) |

| Sort by Name | Sort by Format | Sort by Duration |
|:---:|:---:|:---:|
| ![Sort by Name](doc/ru_sort_name.png) | ![Sort by Format](doc/ru_sort_format.png) | ![Sort by Duration](doc/ru_sort_duration.png) |

---

## ⚠️ Important Rule: ROM Files Are Not Distributed

**This repository publishes only the emulator source code and ROM dumping utilities.**
Neither this repository nor the Releases section contains Yamaha firmware or wave ROM images. To run the synthesizer, each user must **dump the ROM files from their own MU2000 hardware unit**.

Please follow these rules:
* ❌ Do not upload wave ROM or program ROM dumps to GitHub or other platforms.
* ❌ Do not attach ROM images to `Issues`, `Pull Requests`, `Discussions`, or `Releases`.
* ❌ Do not distribute modified firmware or custom `.ydl` files.
* ✅ Download the official Yamaha firmware update (`mu2r1_uw.zip`) only from Yamaha's official website.

---

## ✨ Sound Accuracy & Performance

The original firmware runs as-is, processes MIDI messages, and generates audio. Emulation accuracy was verified by recording a real MU2000 via digital **S/PDIF** output and comparing 1/3-octave spectra:

* **XG & GM Voices:** all 128 GM voices and 1,225 XG voices were tested (C2, C4, C6). At C4, **1,109 of 1,225 voices** match the hardware within **1.5 dB**.
* **Performance Mode:** all 100 performances tested — average difference is **0.61 dB**.
* **Full Effects & Voice Architecture:** system Reverb and Chorus algorithms, send-mode `Variation` block, controllers, drum `NRPN`, `Multi EQ`, and 128-voice polyphony *voice stealing*.
* **JIT Compiler (SH2 & MEG):** translates CPU and DSP code into native machine instructions (`x86-64` and `arm64`), running a dense 16-part song at ~**22%** real-time CPU load (Ryzen 7 9700X).

---

## 🌍 Localization & License

* Interface translations live in open JSON files under **[locale/](locale/)** (including full Russian translation in **[locale/ru/](locale/ru/)**).
* Based on **MAME** (`0.289`) hardware emulation modules under the **BSD-3-Clause** license (see [LICENSE](LICENSE) and [NOTICE.txt](NOTICE.txt)).
