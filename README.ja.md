# 🎹 S-MU2000-RU

**ロシア語UI完全対応のソフトウェア Yamaha MU2000 トーンジェネレーター**

[![Русский](https://img.shields.io/badge/Язык-Русский-blue?style=flat-square)](README.md)
[![English](https://img.shields.io/badge/Language-English-blue?style=flat-square)](README.en.md)
[![Japanese](https://img.shields.io/badge/Language-日本語-red?style=flat-square)](README.ja.md)
[![Web Demo](https://img.shields.io/badge/Web_Demo-ブラウザで試す-success?style=flat-square)](https://kobanoff.github.io/S-MU2000-RU/)
[![Releases](https://img.shields.io/badge/Download-Releases_(Win_%7C_macOS_%7C_Linux)-orange?style=flat-square)](https://github.com/KobanOff/S-MU2000-RU/releases)
[![Formats](https://img.shields.io/badge/Formats-Standalone_%7C_VST3_%7C_CLAP_%7C_AU-purple?style=flat-square)](#daw-での使用)

---

**S-MU2000-RU** は、ハードウェア音源 **Yamaha MU2000** を忠実に再現し、実機のファームウェアをそのまま動作させるソフトウェア・シンセサイザーです。スタンドアロンアプリおよび DAW プラグイン（`VST3`、`CLAP`、`Audio Unit`）として動作し、液晶画面付きのフロントパネルと PC 用エディタを備えています。

> *本プロジェクトはヤマハ株式会社とは無関係の非公式オープンソースプロジェクトです。本家リポジトリは [tarboh/S-MU2000](https://github.com/tarboh/S-MU2000)（X/Twitter ハッシュタグ: `#S_MU2000`）で開発されています。Yamaha、MU2000、XG はヤマハ株式会社の登録商標です。*

### 🚀 クイックスタート

* 📥 **[Windows / macOS / Linux 用ビルドのダウンロード (Releases)](https://github.com/KobanOff/S-MU2000-RU/releases)**
* 🌐 **[ブラウザで直接試す (WebAssembly)](https://kobanoff.github.io/S-MU2000-RU/)** *(実機から吸い出した ROM ファイルが必要です)*

![S-MU2000 スクリーンショット](doc/mu_screenshot.png)

---

## 🆕 S-MU2000-RU での追加・修正点

本家リポジトリと比較して、本フォークでは以下の機能追加および修正を行っています：

* **UI の完全ロシア語化 (`locale/ru/`):** タブ、メニュー、設定画面、パートエディタ、エフェクト画面、ツールチップをすべて翻訳しました。
* **内蔵 MIDI プレイヤーの機能強化:**
  * **「フォーマット」列の追加:** `SysEx` およびバンクセレクト (`CC#0`) に基づき、Yamaha MU2000 標準の 4 モード（`GM`、`GM2`、`GS`、`XG`）を実機仕様に沿って自動判定します。
  * **プレイリストのソート機能:** 追加順（`#`）、曲名、フォーマット、再生時間での並べ替えに対応しました。
  * **列幅の調整機能:** プレイリストの各列の幅をドラッグして自由に変更できます。
  * **キリル文字タグ対応:** MIDI メタデータの `Windows-1251` および `UTF-8` のキリル文字曲名を文字化けなく表示します。
* **UI レイアウトとビルドの修正:** フロントパネル上の長いロシア語ラベルの重なりを解消し、Windows / macOS / Linux 向けの自動リリースビルドを設定しました。

| フロントパネル | パート・音色一覧 | フォーマット表示付き MIDI プレイヤー |
|:---:|:---:|:---:|
| ![パネル](doc/ru_panel.png) | ![一覧](doc/ru_list.png) | ![プレイヤー](doc/ru_player.png) |

| 曲名順ソート | フォーマット順ソート | 再生時間順ソート |
|:---:|:---:|:---:|
| ![曲名順ソート](doc/ru_sort_name.png) | ![フォーマット順ソート](doc/ru_sort_format.png) | ![再生時間順ソート](doc/ru_sort_duration.png) |

---

## ⚠️ 重要ルール：ROM ファイルは配布しません

**本リポジトリではエミュレータのソースコードと ROM 吸い出しツールのみを公開しています。**
リポジトリおよび Releases には、ヤマハのファームウェアや波形 ROM イメージは一切含まれていません。ご自身の **MU2000 実機から ROM ファイルを吸い出して** ご使用ください。

---

## 💾 ROM ファイルの準備

**ROM ファイルは同梱されていません。** 吸い出し手順とツールは **[doc/dump/](doc/dump/)** を参照してください。

| ファイル名 | 用途 |
|------------|------|
| `mu2000_flash.bin` | 4 MB — プログラム ROM（ファームウェア） |
| `dump/xv364a0.ic49` 他 3 ファイル | 32 MB (8 MB × 4) — 波形 ROM（Wave ROM） |
| `standin/sin-table.bin` | 64 KB — MEG 用サイン波テーブル |

---

## 🎹 DAW での使用

DAW でのセットアップ手順は **[doc/vst3.en.md](doc/vst3.en.md)** を参照してください。

* **VST3 / CLAP / Audio Unit:** 4 系統の MIDI 入力バス（A〜D ポート、最大 64 パート）、パッチ選択、状態保存、パラメータオートメーションに対応しています。

---

## 📜 コードの由来とライセンス

主要チップのエミュレーションは **MAME** (`0.289`) の **BSD-3-Clause** ライセンスコードをベースにしています。**S-MU2000** 独自のコードも **BSD-3-Clause** ライセンスで公開されています（詳細は [LICENSE](LICENSE) および [NOTICE.txt](NOTICE.txt) を参照）。
