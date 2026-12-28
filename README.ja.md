# 🎹 S-MU2000-RU

**ロシア語UI完全対応・MIDIプレイヤー強化版 Yamaha MU2000 ソフトウェア音源**

[![Русский](https://img.shields.io/badge/Language-Русский-blue?style=flat-square)](README.md)
[![English](https://img.shields.io/badge/Language-English-blue?style=flat-square)](README.en.md)
[![Web Demo](https://img.shields.io/badge/Web_Demo-ブラウザで試す-success?style=flat-square)](https://kobanoff.github.io/S-MU2000-RU/)
[![Releases](https://img.shields.io/badge/Download-Releases_(Win_%7C_macOS_%7C_Linux)-orange?style=flat-square)](https://github.com/KobanOff/S-MU2000-RU/releases)
[![Formats](https://img.shields.io/badge/Formats-Standalone_%7C_VST3_%7C_CLAP_%7C_AU-purple?style=flat-square)](#daw-での使用)

---

**S-MU2000-RU** は、ハードウェア音源モジュール **Yamaha MU2000** を忠実に再現し、実機のオリジナルファームウェアを無改変で動作させるオープンソースのソフトウェア音源です。スタンドアロンアプリおよび DAW プラグイン（`VST3` / `CLAP` / `Audio Unit`）として動作し、LCD 付きフロントパネルとマウス・キーボード操作対応の PC エディタを備えています。

> *本プロジェクトはヤマハ株式会社とは無関係の非公式オープンソースプロジェクトです。本家リポジトリは [tarboh/S-MU2000](https://github.com/tarboh/S-MU2000)（X/Twitter ハッシュタグ: `#S_MU2000`）で開発されています。Yamaha、MU2000、XG はヤマハ株式会社の登録商標です。*

### 🚀 クイックスタート

* 📥 **[Windows / macOS / Linux 用ビルドをダウンロード (Releases)](https://github.com/KobanOff/S-MU2000-RU/releases)**
* 🌐 **[ブラウザで今すぐ試す (WebAssembly)](https://kobanoff.github.io/S-MU2000-RU/)** *(実機 MU2000 から吸い出した ROM ファイルが必要です)*

![S-MU2000 スクリーンショット](doc/mu_screenshot.png)

---

## 🆕 S-MU2000-RU の主な追加・改善点

本家プロジェクトに対し、本フォークでは以下の機能追加および改善を行っています：

* **ロシア語 UI の完全ローカライズ (`locale/ru/`):** すべてのタブ、メニュー、設定画面、パートエディタ、エフェクト、ツールチップを翻訳（設定画面から英語・日本語などへ切り替え可能）。
* **内蔵 MIDI プレイヤーの強化:**
  * **フォーマット自動判別列:** システムエクスクルーシブ（`SysEx`）およびバンクセレクト（`CC#0`）により、Yamaha MU2000 標準の 4 モード（**`GM`** / **`GM2`** / **`GS`** / **`XG`**）を実機仕様に即して自動判別。
  * **プレイリストの並べ替え:** 番号（`#`）・曲名・フォーマット・再生時間でのソートに対応。
  * **キリル文字メタデータ対応:** `Windows-1251` および `UTF-8` エンコードの曲名タグを文字化けなく表示。
  * **重複ファイルの自動除外:** 同じ MIDI ファイルの二重登録を防止。
* **UI レイアウトとリリースビルドの整備:** 翻訳テキストの重なり・見切れを修正し、Windows / macOS / Linux 向けの自動リリースビルドを整備。

| フロントパネル | パート・音色リスト | フォーマット表示付き MIDI プレイヤー |
|:---:|:---:|:---:|
| ![パネル](doc/ru_panel.png) | ![リスト](doc/ru_list.png) | ![プレイヤー](doc/ru_player.png) |

---

## ⚠️ 重要：ROM ファイルは同梱されていません

**本リポジトリではエミュレータのソースコードおよび ROM 吸い出し用ユーティリティのみを公開しています。**
リポジトリおよび Releases には、ヤマハのファームウェアや波形 ROM イメージは一切含まれていません。使用するには、ご自身で所有する **Yamaha MU2000 実機から ROM ファイルを抽出**する必要があります。

以下のルールを必ずお守りください：
* ❌ 波形 ROM（Wave ROM）やプログラム ROM のダンプデータを GitHub 等にアップロードしないでください。
* ❌ `Issues`、`Pull Requests`、`Discussions`、`Releases` に ROM イメージを添付しないでください（バグ報告にはハッシュ値、ログ、MIDI ファイル、録音データをご使用ください）。
* ❌ 改変ファームウェアやカスタム `.ydl` ファイルを配布しないでください。
* ✅ 公式アップデータ（`mu2r1_uw.zip`）は必ずヤマハ公式サイトからダウンロードしてください。

---

## ✨ 再現精度とパフォーマンス

オリジナルファームウェアをそのまま実行し、MIDI メッセージを受けて発音します。実機 MU2000 の **S/PDIF** デジタル出力録音との 1/3 オクターブ帯域スペクトル比較により精度を検証しています：

* **XG / GM 音色:** GM 128 音色および XG 1,225 音色を検証（C2 / C4 / C6）。C4 では **1,225 音色中 1,109 音色**が実機と **1.5 dB 以内**で一致しています（残り 116 音色のうち 60 音色は、同じ実機を 2 回録音した際の誤差と同等です）。
* **パフォーマンスモード:** 全 100 パフォーマンスを検証し、平均誤差は **0.61 dB**（実機個体差は 0.22 dB）です。
* **エフェクトと発音アーキテクチャの完全再現:** リバーブ・コーラス・センドモードの `Variation` ブロック、各種コントローラ、ドラムパート別 `NRPN`、マルチバンド `Multi EQ`、128 音ポリフォニーのボイススチール処理を再現。
* **SH2 / MEG JIT コンパイラ:** CPU と DSP のコードをネイティブ機械語（`x86-64` / `arm64`）へ変換。全 16 パートが連続発音する高負荷テスト曲でも、CPU 負荷は実時間の約 **22%**（Ryzen 7 9700X）です。

アーキテクチャの詳細は [doc/design.md](doc/design.md)、開発タスクは [doc/todo.md](doc/todo.md) を参照してください。

---

## 🎛 MAME との違い

本ソフトは Yamaha MU2000 のハードウェア（**SH7043** CPU + **SWP30** 音源チップ × 2）をエミュレートし、純正ファームウェアをそのまま実行します。

独自の内部タイマーに依存し外部シーケンサー駆動時にタイミングのズレが蓄積する **MAME** とは異なり、**S-MU2000** はホスト（DAW）やオーディオデバイスのバッファに直接同期して動作するため、低遅延で安定したタイミングを実現します。

---

## 💾 ROM ファイルの準備

**ROM ファイルは付属しません。** 吸い出し手順とツールは **[doc/dump/](doc/dump/)** にあります。

抽出したファイルを `rom`（または `roms`）フォルダに配置してください：

| ファイル名 | 内容 |
|------------|------|
| `mu2000_flash.bin` | 4 MB — プログラム ROM（本体ファームウェア） |
| `dump/xv364a0.ic49` 他 3 ファイル | 32 MB（8 MB × 4）— 波形 ROM（サンプルデータ） |
| `standin/sin-table.bin` | 64 KB — MEG DSP 用サイン波テーブル |

**ROM の検索パス:**
GUI（`gui`）を引数なしで初回起動すると、環境変数 `S_MU2000_ROMS`、設定フォルダ内の `roms`、実行ファイル横の `roms` を自動検索します。見つからない場合はフォルダ選択ダイアログが開き、選択したパスが `roms.txt` に保存されて `gui` と各プラグインで共有されます。

**入手方法：**
* **プログラム ROM（`mu2000_flash.bin`）:** 実機からの吸い出しは不要です。ヤマハ公式アップデータ（`mu2r1_uw.zip`）内の標準 SysEx から生成でき、MAME の SHA1 ハッシュと完全一致します。
* **USB 経由での波形 ROM 吸い出し（約 36 分）:** 本体の分解や MIDI インターフェースは不要です。一時ダンパーを RAM に読み込み、SWP30 経由で直接メモリを読み出して USB 転送します（ブートローダは書き換えません）。
* **ファームウェア無変更での吸い出し（MIDI 経由で約 4 時間）:** `shingo45endo` 氏によるブラウザツール [mu-wave-romdumper](https://shingo45endo.github.io/mu-wave-romdumper/) を使用し、標準 SysEx リクエストで読み出します（MIDI In/Out が必要）。

---

## 📖 使い方とコマンドライン

ユーザーマニュアル: **[doc/manual.en.md](doc/manual.en.md)** / **[doc/manual.ru.md](doc/manual.ru.md)**

### 主なコマンドラインツール

```text
build/gui.exe    <romフォルダ> [--midi 番号] [--midi-b/-c/-d 番号]  フロントパネル付きで起動
                 [--host-midi]                      USB ではなく DIN ポート（A / B）を使用
                 [--play song.mid]                  MIDI ファイルを再生
                 [--exclusive] [--audio デバイス名] [--latency ms]  オーディオ出力設定
                 [--editor] [--list-window]         起動時に PC エディタ / パート一覧を開く
                 [--factory] [--nomidi] [--fast-midi]
build/gui.exe    <romフォルダ> --lcd                LCD のみのコンパクト表示で起動
build/gui.exe    --list                             利用可能な MIDI / オーディオデバイス一覧を表示
build/live.exe   <romフォルダ> [--midi 番号] [--fast-midi]  GUI なしのリアルタイム MIDI 再生
build/render.exe <romフォルダ> <MIDI> <出力.wav> [秒]  MIDI ファイルの高速オフライン WAV 書き出し
                 [--reset gm|gs|xg] [--usb] [--fast-midi]
                 [--card image.img] [--adc-in input.wav]
                 [--sample-rate Hz] [--bit-depth 8|16|24|32] [--gain 倍率] [--normalize]
build/panel.exe  <romフォルダ> [--keys "play,edit"] [--list]  CLI からパネルボタンを操作
build/boot.exe   <romフォルダ> [サイクル数]         ファームウェア起動テスト
build/statetest.exe <romフォルダ> [MIDI]            ステート保存・復元の検証
build/blocktime.exe <rom> <MIDI> <フレーム> [秒] [回数]  オーディオブロック処理時間の計測
build/midisend.exe <MIDIファイル> [--port 番号]     実機への MIDI ストリーミング送信
build/rec.exe    <番号> <wav> <秒> [--send <番号> <MIDI>]  実機からのリファレンス録音
```

### 主な機能

* **4 系統の独立 MIDI ポート（A〜D、最大 64 パート）:** 標準では USB モード（`HOST SELECT = USB`）、`--host-midi` 指定時は DIN モード（ポート A・B、32 パート）で動作します。パネルの `MIDI IN A` ジャックのクリックまたは右クリック → *Settings → MIDI* から随時変更可能です。
* **3 つの表示モード（[doc/gui.en.md](doc/gui.en.md)）:**
  * **Panel** — LCD 画面、35 個のボタン、データダイヤルを備えたフロントパネル（`panel.txt` で外観カスタマイズ可能：[doc/panel-editing.md](doc/panel-editing.md)）。
  * **Editor** — SOL2 風の PC エディタ（フィルタ、EG エンベロープ、エフェクトセンド、パート別音色選択）。
  * **Effects** — リバーブ、コーラス、バリエーション、インサーションエフェクト 2 系統の編集（[doc/effects.md](doc/effects.md)）。
* **不揮発性メモリ（NVRAM）:** *Utility* 設定やマスターボリュームは終了時に `%LOCALAPPDATA%\S-MU2000\nvram\` へ保存されます。初期化は `--factory` または `POWER` メニューの *Factory reset* から行えます。
* **SmartMedia と A/D INPUT:** 仮想 SmartMedia カードおよび外部オーディオ入力からのサンプリングに対応。
* **高精度リサンプリング:** 48,000 Hz 動作時は独自の `sinc` リサンプラーで内部 44,100 Hz 音声を変換します。

---

## 🎹 DAW での使用

DAW セットアップガイド: **[doc/vst3.en.md](doc/vst3.en.md)**（[Reason](doc/reason.md) および [Cakewalk Sonar](doc/sonar.md) 向けの補足もあります）。

### VST3（Windows / macOS / Linux）
* `%LOCALAPPDATA%\Programs\Common\VST3` または `C:\Program Files\Common Files\VST3` に配置します。
* バンドル内の `Contents/Resources/roms.txt` または `%LOCALAPPDATA%\S-MU2000\roms.txt` に ROM フォルダのパスを 1 行で記載してください。
* 4 系統の MIDI 入力バス（ポート A〜D、64 パート）、`IUnitInfo` による音色選択（Cubase 等）、DAW プロジェクトへの状態保存、**パラメータオートメーション**（ボリューム、フィルタ、EG、EQ など：[doc/automation.md](doc/automation.md)）に対応。

```bash
make vst3             # build/S-MU2000.vst3/ をビルド
make install-vst3     # システムの VST3 フォルダへインストール
make probe            # DAW なしでプラグイン読み込みと発音をテスト
```

### CLAP（Windows / Linux / macOS）
* `C:\Program Files\Common Files\CLAP` または `%LOCALAPPDATA%\Programs\Common\CLAP` に配置します。
* 4 系統の MIDI ポート（A〜D）と全パラメータのオートメーションに対応。

```bash
make clap             # build/S-MU2000.clap をビルド
make install-clap     # CLAP フォルダへインストール
```

### Audio Unit / AUv2（macOS）
* ユニバーサルバイナリ（`Apple Silicon` / `Intel`）に対応。リリース版の実行には **macOS 11 Big Sur 以降**が必要です（[doc/porting-macos.md](doc/porting-macos.md)）。

---

## ⚙️ 設定と低レイテンシ化

ツールバー、右クリックメニュー、または `--settings` オプションから **Settings** を開けます：

* **General:** 表示言語の選択（日本語・英語・ロシア語など）。
* **Audio:** オーディオデバイスおよびドライバ（`WASAPI` / `CoreAudio` / `ALSA`、`make ASIO=1` ビルド時は `ASIO`）、サンプルレート、バッファサイズ、レイテンシ、DC フィルタ、ピークリミッター。
* **Emulation:** ネイティブ C++ エフェクト、ファームウェアバイパス、高密度 MIDI ストリームの最適化。

### ラウンドトリップ遅延の実測値（MIDI 入力〜オーディオ出力）

| オーディオ出力モード | 改善前 | 改善後 |
|----------------------|--------|--------|
| **排他モード（`--exclusive`）** | 117 ms | **16 ms** |
| **共有モード（Shared mode）** | 約 110 ms | **50 ms** |

**Windows で最小遅延にするコツ：**
1. 排他モード **`--exclusive --latency 10`** を使用します（512 フレーム時のバッファ遅延はわずか **11.6 ms**）。共有モードでは Windows ミキサーの仕様上、約 38 ms が下限となります。
2. **`--audio "デバイス名"`** で出力先を固定します（デバイス名は `--list` で確認可能）。
3. オーディオインターフェースのサンプルレートを **44,100 Hz**（MU2000 のネイティブレート）に設定するとリサンプリングが無効化され、バッファサイズを **256 サンプル**まで下げられます。

---

## 🛠 ソースからのビルド

**C++20** 対応コンパイラ（Windows は `MinGW-w64 g++`、macOS は `Apple clang++`、Linux は `g++`）が必要です。

### Linux でのビルド
> *Linux 版 GUI / VST3 / CLAP 対応は `spessasus` 氏（PR #33）により実装されました。詳細は [doc/linux.md](doc/linux.md) および [doc/porting-linux-gui.md](doc/porting-linux-gui.md) を参照してください。*

依存パッケージのインストール（Debian/Ubuntu または Arch Linux）：

```bash
sudo apt install build-essential libasound2-dev libcairo2-dev libfontconfig-dev libsdl3-dev

# Arch Linux の場合:
sudo pacman -Sy base-devel alsa-lib cairo fontconfig sdl3
```

ビルドと実行：

```bash
make                                       # build-linux/ に全ツール・GUI・VST3・CLAP をビルド
build-linux/gui roms                       # フロントパネル付きで起動（F2 / F3 でエディタ表示）
make test                                  # リグレッションテストを実行（ROM + numpy が必要）
```

---

## 🌍 ローカライズ（多言語対応）

UI の文字列、メニュー、ツールチップ、設定項目はすべて **[locale/](locale/)** 内の JSON ファイルで管理されています（本リポジトリでは **[locale/ru/](locale/ru/)** にロシア語翻訳を追加しています）。再コンパイルなしで翻訳の編集が可能です（詳細は [locale/README.md](locale/README.md)）。

---

## 📜 コードの由来とライセンス

主要チップのエミュレーションは **MAME**（バージョン `0.289`）のコードをベースにしています。MAME 全体は GPL ですが、本プロジェクトで使用しているモジュールはすべて **BSD-3-Clause** ライセンスのものです：

| リポジトリ内のモジュール | 出典と著作者 |
|--------------------------|--------------|
| `src/mame/sound/swp30.*` | MAME `src/devices/sound/swp30.*` — Olivier Galibert |
| `src/mame/cpu/sh*` | MAME `src/devices/cpu/sh/` — Olivier Galibert, David Haywood |
| `src/mame/machine/sci4.*` | MAME `src/devices/machine/sci4.*` |
| `src/mame/video/hd44780.*` | MAME `src/devices/video/hd44780.*` — Sandro Ronco |
| `src/mame/ymmu2000.cpp` | MAME `src/mame/yamaha/ymmu2000.cpp` |
| `art/mame/` | フロントパネル画像 — hap, Felipe Sanches (CC0-1.0) |

* **VST3** ヘッダ（`third_party/vst3/pluginterfaces`、Steinberg）、**CLAP** ヘッダ（`third_party/clap`、Alexandre BIQUE）、**Dear ImGui**（`third_party/imgui`、Omar Cornut）は **MIT** ライセンスのもとで使用しています。
* **S-MU2000** 独自のコードは **BSD-3-Clause** ライセンスで公開されています（[LICENSE](LICENSE) および [NOTICE.txt](NOTICE.txt) を参照）。

---

## 🤝 本家プロジェクト（MAME）への貢献

実機 MU2000 との比較によって発見された SWP30 チップや SH2 / MEG プロセッサのエミュレーション不具合の修正は、随時 **MAME** 本家へ還元されています（詳細は [doc/upstream.md](doc/upstream.md)）：

| Pull Request | 修正内容 |
|--------------|----------|
| [mamedev/mame#16075](https://github.com/mamedev/mame/pull/16075) | ループ長マスクおよびロングノート時のピッチ制限修正 |
| [mamedev/mame#16115](https://github.com/mamedev/mame/pull/16115) | `iir2` レジスタ順と DPCM 累積処理の修正 |
| [mamedev/mame#16140](https://github.com/mamedev/mame/pull/16140) | リバーブメモリ有効レジスタの読み出し修正 |
| [mamedev/mame#16141](https://github.com/mamedev/mame/pull/16141) | MEG 動的リコンパイラ（DRC）の動作差異修正 |
| [mamedev/mame#16142](https://github.com/mamedev/mame/pull/16142) | MEG メモリ読み出し時の絶対アドレッシング修正 |
| [mamedev/mame#16143](https://github.com/mamedev/mame/pull/16143) | 逆再生時のサンプル補間順序の修正 |
