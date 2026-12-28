# 🎹 S-MU2000-RU

**ロシア語UI完全対応のソフトウェア Yamaha MU2000 トーンジェネレーター**

[![Russian](https://img.shields.io/badge/Language-Русский-blue?style=flat-square)](README.md)
[![English](https://img.shields.io/badge/Language-English-blue?style=flat-square)](README.en.md)
[![Web Demo](https://img.shields.io/badge/Web_Demo-ブラウザで試す-success?style=flat-square)](https://kobanoff.github.io/S-MU2000-RU/)
[![Releases](https://img.shields.io/badge/Download-Releases_(Win_%7C_macOS_%7C_Linux)-orange?style=flat-square)](https://github.com/KobanOff/S-MU2000-RU/releases)
[![Formats](https://img.shields.io/badge/Formats-Standalone_%7C_VST3_%7C_CLAP_%7C_AU-purple?style=flat-square)](#daw-での使用)

---

**S-MU2000-RU** は、ハードウェア音源 **Yamaha MU2000** を忠実に再現し、実機のオリジナルファームウェアをそのまま実行するソフトウェアシンセサイザーです。スタンドアロンアプリおよび DAW プラグイン（`VST3`、`CLAP`、`Audio Unit`）として動作し、液晶画面付きのフロントパネルとマウス・キーボード操作用の PC エディタを備えています。

> *ヤマハ株式会社とは無関係の非公式オープンソースプロジェクトです。オリジナル版は [tarboh/S-MU2000](https://github.com/tarboh/S-MU2000)（X/Twitter ハッシュタグ `#S_MU2000`）で開発されています。Yamaha、MU2000、XG はヤマハ株式会社の登録商標です。*

### 🚀 クイックスタート

* 📥 **[Windows / macOS / Linux 用ビルドをダウンロード (Releases)](https://github.com/KobanOff/S-MU2000-RU/releases)**
* 🌐 **[ブラウザで直接試す (WebAssembly)](https://kobanoff.github.io/S-MU2000-RU/)** *（実機 MU2000 から吸い出した ROM ファイルが必要です）*

![S-MU2000 スクリーンショット](doc/mu_screenshot.png)

---

## 🆕 S-MU2000-RU の新機能と改善点

オリジナル版と比較して、本フォークでは以下の機能追加・改善を行っています：

* **ロシア語 UI の完全翻訳 (`locale/ru/`):** すべてのタブ、メニュー、設定画面、パートエディタ、エフェクト、ツールチップを翻訳しました。
* **内蔵 MIDI プレイヤーの強化:**
  * **「フォーマット」列の追加:** `SysEx` およびバンクセレクト（`CC#0`）により、Yamaha MU2000 標準の 4 モード（`GM`、`GM2`、`GS`、`XG`）を自動判別します。
  * **プレイリストのソート機能:** 番号（`#`）、曲名、フォーマット、再生時間での並べ替えに対応しました。
  * **列幅の調整:** プレイリストの各列の幅をマウスで自由に調整できます。
  * **MIDI タグのキリル文字対応:** `Windows-1251` および `UTF-8` エンコードの曲名を文字化けせずに正しく表示します。
* **UI レイアウトとビルドの改善:** ロシア語表記時のラベル重なりを修正し、Windows・macOS・Linux 向けの自動リリースビルドを構成しました。

| フロントパネル | パート・音色一覧 | 列幅の調整 |
|:---:|:---:|:---:|
| ![パネル](doc/ru_panel.png) | ![リスト](doc/ru_list.png) | ![プレイヤー](doc/ru_player.png) |

| 曲名でソート | フォーマットでソート | 再生時間でソート |
|:---:|:---:|:---:|
| ![曲名でソート](doc/ru_sort_name.png) | ![フォーマットでソート](doc/ru_sort_format.png) | ![再生時間でソート](doc/ru_sort_duration.png) |

---

## ⚠️ 重要事項：ROM ファイルは配布しません

**本リポジトリではエミュレータのソースコードと ROM 吸い出しツールのみを公開しています。**
ファームウェアや波形 ROM イメージは一切含まれていません。使用するには、**ご自身の MU2000 実機から ROM ファイルを吸い出す**必要があります。

* ❌ 波形 ROM やプログラム ROM のダンプを GitHub 等にアップロードしないでください。
* ❌ `Issues`、`Pull Requests`、`Discussions`、`Releases` に ROM イメージを添付しないでください。
* ✅ 公式ファームウェアアップデート（`mu2r1_uw.zip`）はヤマハ公式サイトからのみダウンロードしてください。

---

## 🌍 ローカライズとライセンス

* UI 翻訳は **[locale/](locale/)** 内の JSON ファイル（ロシア語翻訳は **[locale/ru/](locale/ru/)**）で管理されています。
* **MAME**（`0.289`）のハードウェアエミュレーションモジュールをベースにしており、**BSD-3-Clause** ライセンスの下で公開されています（詳細は [LICENSE](LICENSE) および [NOTICE.txt](NOTICE.txt) を参照）。
