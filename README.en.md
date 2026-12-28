# 🎹 S-MU2000-RU

**Software Yamaha MU2000 Tone Generator with Full Russian Interface**

[![Русский](https://img.shields.io/badge/Язык-Русский-blue?style=flat-square)](README.md)
[![English](https://img.shields.io/badge/Language-English-red?style=flat-square)](README.en.md)
[![Japanese](https://img.shields.io/badge/Language-日本語-blue?style=flat-square)](README.ja.md)
[![Web Demo](https://img.shields.io/badge/Web_Demo-Run_in_Browser-success?style=flat-square)](https://kobanoff.github.io/S-MU2000-RU/)
[![Releases](https://img.shields.io/badge/Download-Releases_(Win_%7C_macOS_%7C_Linux)-orange?style=flat-square)](https://github.com/KobanOff/S-MU2000-RU/releases)
[![Formats](https://img.shields.io/badge/Formats-Standalone_%7C_VST3_%7C_CLAP_%7C_AU-purple?style=flat-square)](#using-in-a-daw)

---

**S-MU2000-RU** is a software synthesizer that accurately emulates the **Yamaha MU2000** hardware tone generator and runs its original firmware unmodified. It works both as a standalone application and as a DAW plugin (`VST3`, `CLAP`, `Audio Unit`), featuring an interactive front panel with an LCD display and a built-in PC editor.

> *Unofficial open-source project not affiliated with Yamaha Corporation. Upstream development takes place at [tarboh/S-MU2000](https://github.com/tarboh/S-MU2000) (X/Twitter hashtag: `#S_MU2000`). Yamaha, MU2000, and XG are trademarks of Yamaha Corporation.*

### 🚀 Quick Start

* 📥 **[Download Prebuilt Releases for Windows, macOS, and Linux](https://github.com/KobanOff/S-MU2000-RU/releases)**
* 🌐 **[Try Directly in Your Browser (WebAssembly)](https://kobanoff.github.io/S-MU2000-RU/)** *(requires ROM files dumped from your MU2000)*

![S-MU2000 Screenshot](doc/mu_screenshot.png)

---

## 🆕 What's New & Fixed in S-MU2000-RU

Compared to the upstream repository, this fork includes the following enhancements and fixes:

* **Complete Russian Localization (`locale/ru/`):** translated tabs, menus, settings dialogs, part editor, effects panels, and tooltips.
* **Enhanced Built-in MIDI Player:**
  * **Format Column:** accurate automatic detection of the four standard Yamaha MU2000 modes (`GM`, `GM2`, `GS`, `XG`) via `SysEx` messages and bank select (`CC#0`), verified against hardware Yamaha behavior.
  * **Playlist Sorting:** sort tracks by playlist order (`#`), title, format, and duration.
  * **Resizable Columns:** freely adjust column widths in the playlist table to fit window sizes and long track names.
  * **Cyrillic Support in MIDI Metadata:** proper display of `Windows-1251` and `UTF-8` Cyrillic song titles without garbled text.
* **UI Layout & Build Fixes:** resolved overlapping Russian labels on the front panel and configured automated cross-platform builds for Windows, macOS, and Linux.

| Front Panel | Parts & Voices List | MIDI Player with Formats |
|:---:|:---:|:---:|
| ![Panel](doc/ru_panel.png) | ![List](doc/ru_list.png) | ![Player](doc/ru_player.png) |

| Sort by Title | Sort by Format | Sort by Duration |
|:---:|:---:|:---:|
| ![Sort by Title](doc/ru_sort_name.png) | ![Sort by Format](doc/ru_sort_format.png) | ![Sort by Duration](doc/ru_sort_duration.png) |

---

## ⚠️ Important Rule: No ROM Files Distributed

**This repository distributes only the emulator source code and ROM-dumping tools.**
Neither this repository nor its Releases contain or will ever contain Yamaha firmware or wave ROM images. Each user must **dump the ROM files from their own physical MU2000 unit**.

Please follow these rules:
* ❌ Do not upload wave ROM or program ROM dumps to GitHub or elsewhere.
* ❌ Do not attach ROM images to Issues, Pull Requests, Discussions, or Releases (use hashes, logs, MIDI, and audio recordings for bug reports).
* ❌ Do not distribute modified firmware or custom `.ydl` files.
* ✅ Download the official Yamaha update (`mu2r1_uw.zip`) only from Yamaha's official website.

---

## ✨ Sound Accuracy & Performance

The original firmware runs unmodified, receives MIDI messages, and renders audio. Emulation accuracy was verified by recording a physical MU2000 via digital **S/PDIF** output and performing 1/3-octave spectral comparisons:

* **XG & GM Voices:** all 128 GM voices and 1,225 XG voices tested (notes C2, C4, C6). At C4, **1,109 of 1,225 voices** match the hardware within **1.5 dB** (60 of the remaining 116 fall within the normal run-to-run variation of the same hardware unit).
* **Performance Mode:** all 100 performances tested — mean difference is **0.61 dB** (unit-to-unit hardware variance is 0.22 dB).
* **Full Effects & Voice Architecture:** system Reverb, Chorus, Variation (send mode), controllers, drum `NRPN`, multi-band `Multi EQ`, and 128-voice polyphony voice-stealing algorithms.
* **JIT Recompiler (SH2 & MEG):** translates CPU and DSP code into native `x86-64` and `arm64` instructions (~**22%** real-time CPU load on a dense 16-part test track on Ryzen 7 9700X).

See [doc/design.md](doc/design.md) for architecture details and [doc/todo.md](doc/todo.md) for current tasks.

---

## 💾 Preparing ROM Files

**ROM files are not included.** Detailed dumping instructions and utilities are located in **[doc/dump/](doc/dump/)**.

Place the extracted files into a `rom` (or `roms`) folder:

| File | Description |
|------|-------------|
| `mu2000_flash.bin` | 4 MB — Program ROM (firmware) |
| `dump/xv364a0.ic49` + 3 more files | 32 MB (8 MB × 4) — Wave ROM (sample memory) |
| `standin/sin-table.bin` | 64 KB — MEG sine lookup table |

---

## 🎹 Using in a DAW

Setup instructions for DAWs are available in **[doc/vst3.en.md](doc/vst3.en.md)** (with dedicated notes for [Reason](doc/reason.md) and [Cakewalk Sonar](doc/sonar.md)).

* **VST3:** 4 MIDI input buses (ports A–D, 64 parts), `IUnitInfo` patch selection, state recall, and parameter automation ([doc/automation.md](doc/automation.md)).
* **CLAP:** 4 MIDI ports (A–D) and full parameter automation.
* **Audio Unit / AUv2 (macOS):** universal binary (`Apple Silicon` & `Intel`) requiring **macOS 11 Big Sur or later**.

---

## 🌍 Localization

All UI strings are stored in JSON files under **[locale/](locale/)** (with full Russian translation in **[locale/ru/](locale/ru/)**). See [locale/README.md](locale/README.md) to add or refine translations without recompiling.

---

## 📜 Code Provenance & Licenses

Core chip emulation is **based on MAME** (`0.289`) using modules licensed under **BSD-3-Clause**. **VST3**, **CLAP**, and **Dear ImGui** headers/libraries are used under the **MIT** license. Original **S-MU2000** code is licensed under **BSD-3-Clause** (see [LICENSE](LICENSE) and [NOTICE.txt](NOTICE.txt)).
