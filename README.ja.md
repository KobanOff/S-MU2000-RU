# 🎹 S-MU2000-RU

**ロシア語フル対応 ソフトウェア音源 Yamaha MU2000 エミュレーター**

[![Russian](https://img.shields.io/badge/Language-Русский-blue?style=flat-square)](README.md)
[![English](https://img.shields.io/badge/Language-English-blue?style=flat-square)](README.en.md)
[![Web Demo](https://img.shields.io/badge/Web_Demo-ブラウザで試す-success?style=flat-square)](https://kobanoff.github.io/S-MU2000-RU/)
[![Releases](https://img.shields.io/badge/Download-Releases_(Win_%7C_macOS_%7C_Linux)-orange?style=flat-square)](https://github.com/KobanOff/S-MU2000-RU/releases)
[![Formats](https://img.shields.io/badge/Formats-Standalone_%7C_VST3_%7C_CLAP_%7C_AU-purple?style=flat-square)](#daw-での使用)

---

**S-MU2000-RU** は、ハードウェア音源モジュール **Yamaha MU2000** を忠実に再現し、純正ファームウェアを無改変で動作させるソフトウェア・トーンジェネレーターです。スタンドアロンアプリおよび DAW プラグイン（`VST3`、`CLAP`、`Audio Unit`）として動作し、LCD 付きのフロントパネルや PC 用エディタ画面を備えています。

> *本プロジェクトはヤマハ株式会社とは無関係の非公式オープンソースプロジェクトです。本家リポジトリは [tarboh/S-MU2000](https://github.com/tarboh/S-MU2000)（X/Twitter タグ: `#S_MU2000`）で開発されています。Yamaha、MU2000、XG はヤマハ株式会社の登録商標です。*

### 🚀 クイックスタート

* 📥 **[Windows / macOS / Linux 用ビルドのダウンロード (Releases)](https://github.com/KobanOff/S-MU2000-RU/releases)**
* 🌐 **[ブラウザで直接試す (WebAssembly)](https://kobanoff.github.io/S-MU2000-RU/)** *(実機 MU2000 から吸い出した ROM ファイルが必要です)*

---

## 🆕 S-MU2000-RU の主な追加・修正点

本家プロジェクトに対して、以下の機能追加および改善を行っています：

* **UI の完全ロシア語化 (`locale/ru/`):** すべてのタブ、メニュー、設定画面、パートエディタ、エフェクト、ツールチップを翻訳しました。
* **内蔵 MIDI プレイヤーの強化:**
  * **「フォーマット」列の追加:** `SysEx` メッセージおよびバンクセレクト (`CC#0`) に基づき、Yamaha MU2000 標準の 4 モード（`GM`、`GM2`、`GS`、`XG`）を実機仕様に沿って正確に自動判別します。
  * **プレイリストのソート機能:** 番号（`#`）、曲名、フォーマット、再生時間での並べ替えに対応しました。
  * **列幅の調整機能:** 長い曲名に合わせてプレイリスト表の各列の幅を自由にドラッグ調整できます。
  * **MIDI タグのキリル文字対応:** `Windows-1251` および `UTF-8` の曲名やメタデータを文字化けなく表示します。
* **レイアウトとビルドの修正:** 長いロシア語ラベルの重なりを修正し、Windows / macOS / Linux 向けリリースの自動ビルドを整えました。

| フロントパネル | パート・音色一覧 | 列幅の調整 |
| :---: | :---: | :---: |
| ![パネル](doc/ru_panel.png) | ![リスト](doc/ru_list.png) | ![列幅の調整](doc/ru_player.png) |

| 曲名でソート | フォーマットでソート | 再生時間でソート |
| :---: | :---: | :---: |
| ![曲名でソート](doc/ru_sort_name.png) | ![フォーマットでソート](doc/ru_sort_format.png) | ![再生時間でソート](doc/ru_sort_duration.png) |

---

## ⚠️ 重要なお知らせ：ROM ファイルは配布していません

**本リポジトリではエミュレーターのソースコードと ROM 吸い出し用ツールのみを公開しています。**
リポジトリおよび Releases にはヤマハのファームウェアや波形 ROM ファイルは一切含まれていません。ご利用の際は、**ご自身の MU2000 実機から ROM ファイルを吸い出して**ご用意ください。

* ❌ 波形 ROM（`wave ROM`）やプログラム ROM（`program ROM`）のダンプデータを公開・アップロードしないでください。
* ❌ `Issues`、`Pull Requests`、`Discussions`、`Releases` に ROM イメージを添付しないでください。
* ✅ ヤマハ公式アップデータ（`mu2r1_uw.zip`）は必ずヤマハ公式サイトからダウンロードしてください。

---

## 💾 ROM ファイルの準備

ROM ファイルの吸い出し手順とツールは **[doc/dump/](doc/dump/)** にあります。抽出したファイルを `rom`（または `roms`）フォルダに配置してください：

| ファイル名 | 用途 |
|------------|------|
| `mu2000_flash.bin` | 4 MB — プログラム ROM（モジュール本体ファームウェア） |
| `dump/xv364a0.ic49` ほか 3 ファイル | 32 MB (8 MB × 4) — 波形 ROM（Wave ROM サンプル） |
| `standin/sin-table.bin` | 64 KB — MEG ブロック用サイン波テーブル |

---

## 🎹 DAW での使用

詳細なセットアップ手順は **[doc/vst3.en.md](doc/vst3.en.md)** を参照してください。

* **VST3 / CLAP (Windows, macOS, Linux):** 4 系統の MIDI ポート（A〜D、最大 64 パート）、音色選択、パラメータオートメーションに対応しています。
* **Audio Unit / AUv2 (macOS):** `Apple Silicon` / `Intel` ユニバーサルビルド対応（**macOS 11 Big Sur 以降**）。

---

## 📜 ライセンスと出典

* ハードウェアエミュレーション部（`src/mame/`）は **MAME** (`0.289`) の **BSD-3-Clause** ライセンスコードをベースにしています。
* **S-MU2000** 本体のコードは **BSD-3-Clause** ライセンスの下で公開されています（[LICENSE](LICENSE)、[NOTICE.txt](NOTICE.txt)）。
