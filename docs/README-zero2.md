# CPZ BASIC Zero2（Raspberry Pi Zero 2 W向け非公式移植）

> ※**初代 Raspberry Pi Zero W（BCM2835）の方は本ドキュメントの
> 対象外です。** 64 ビットカーネルが動かないため、32 ビット版の
> `zerow-basic/`（`kernel.img`）を使用してください →
> **`docs/README-zerow.md`** / `boot/zerow/`

M5Stack **CardputerZero** 向けの CPZ BASIC（本リポジトリの
`cardputerzero-basic/`）を、**通常の Raspberry Pi Zero 2 W** で
動くように移植したものです。ディレクトリは `zero2-basic/`、
起動タイトルは「CPZ BASIC Zero2 1.0.0」です。

> **本プロジェクトは非公式の個人移植です。** 株式会社 jig.jp および
> M5Stack、Raspberry Pi Ltd とは関係ありません。
> 「IchigoJam」は、株式会社 jig.jp の登録商標です。

## 概要

- BASIC コア（IchigoJam_BASIC、MIT ライセンス）と土台のベアメタル
  フレームワーク **Circle**（GPLv3、RASPPI=3 / AARCH=64 でビルド）は
  CardputerZero 版と共通です。Pi Zero 2 W は CardputerZero の SoC
  （CM0）と同一系統（BCM2710A1）のため、`kernel8.img` の作り方は
  同じです
- 差分はプラットフォーム層のみ: CardputerZero 固有のハードウェア
  （M5IOE1、TCA8418 内蔵キーボード、ST7789v3 内蔵 LCD、ES8389
  コーデック、Grove/PbHub、BQ27220 電池残量計）を取り除き、
  Pi Zero 2 W の 40 ピン GPIO ヘッダと HDMI に置き換えました
- SAVE/LOAD は CardputerZero 版と同じ `CPZB/CPZBnn.TXT`
  （テキスト形式）なので、microSD のプログラムファイルは両機種で
  そのままやり取りできます
- サウンドは HDMI 音声（48kHz ステレオ）。モニタ／TV のスピーカーから
  BEEP/PLAY が鳴ります。Wave テーブル合成・MML 拡張
  （`@` 楽器切替、`V` 音量）は CardputerZero 版と同一です

## 必要なもの

- Raspberry Pi Zero 2 W 本体
- microSD カード（FAT32）
- HDMI モニタ（BASIC の表示は HDMI のみです）
- USB キーボード（micro-USB OTG 変換アダプタ経由で接続）
- ビルド用 PC（自分でビルドする場合のみ。Linux 環境で確認）

## ソースの取得（自分でビルドする場合）

CardputerZero 版と同じく、`fetch_sources.sh` で依存ツリー2点を
固定版で取得します（CardputerZero 版と同一レイアウト）。

```
./fetch_sources.sh
```

## ビルド手順

ツールチェーンは **Arm GNU Toolchain 13.3.Rel1**
（`aarch64-none-elf`、x86_64 ホスト版）で確認しています。

```
export PATH=<toolchain>/bin:$PATH

# 1. Circle 本体と使う addon をビルド（CardputerZero 版と共通）
cd circle
./configure -r 3 -p aarch64-none-elf-
./makeall
make -C addon/SDCard
make -C addon/fatfs
cd ..

# 2. 本移植をビルド
cd zero2-basic
make
# → kernel8.img ができます
```

## 書き込み手順

**コピーするファイルはすべて準備済みです。** `boot/zero2/` の中身を
FAT32 でフォーマットした microSD のルート直下にコピーするだけです
（別 PC へ持ち運ぶ場合は、同じ内容をまとめた
`boot/cpz-basic-zero2-sd.zip` も用意してあります）。

| ファイル | 出所 |
|---|---|
| `bootcode.bin` | Raspberry Pi 公式ファームウェア（Circle 51.1 確認版。`boot/zero2/` に同梱） |
| `start.elf` | 同上 |
| `fixup.dat` | 同上 |
| `bcm2710-rpi-zero-2-w.dtb` | 同上（`bcm2710-rpi-zero-2.dtb` でも可） |
| `config.txt` | 本リポジトリの `boot/zero2/config.txt` |
| `kernel8.img` | `zero2-basic/` でビルド（同梱のものは最新ビルド） |
| `INSTALL.txt` | 簡易手順のメモ（カードにあってもなくても動作に影響なし） |

CardputerZero 版と違い、ブートファームウェアは **Raspberry Pi
公式のもの** で動きます（M5Stack 自家ビルドの `start.elf` は不要）。
公式ファームウェアのバイナリは `licenses/LICENCE.broadcom` の条件で
再配布されるため `boot/zero2/` に同梱しています。`zero2-basic/` を
再ビルドしたら、できた `kernel8.img` を `boot/zero2/` へコピーして
からカードへ書き込んでください。

カードを本体に挿して電源を入れると、CPZ BASIC Zero2 が起動します。
起動の最初に画面が黒く切り替わり（ここでカーネルが動き始めたことが
分かります）、左上に起動ログが数行表示された後、タイトル画面に
変わります。

## 起動しないときの切り分け

**まず ACT LED（緑色の小さいLED）を観察してください。** 本リポジトリの
カーネル（Zero2 版・CardputerZero 版共通）は、ログ出力より前に起動直後
に ACT LED を5回点滅させます。電源投入時に**一切点滅しない場合は
カーネルが実行されていません**（ブートファイル／カード側の問題）。
点滅するのに画面が進まない場合はカーネル内部で停止しています。

`boot/test/` に切り分け用のテストカーネルと手順書
（`README.txt`）を用意してあります。カードは `boot/zero2/` の内容の
ままで、テストカーネルを `kernel8.img` に改名して差し替えるだけです。

- **虹色の画面のまま** → カーネルが起動できていません。
  `config.txt` / `kernel8.img` のコピー漏れ、SDカードのフォーマット
  （FAT32、ルート直下）を確認してください
- **黒い画面のまま止まる** → カーネルは動いていますが途中で停止して
  います。画面に表示されている起動ログの一番下の行が停止位置です
  （フレームバッファ確保 → I2C1 → USB → microSD → サウンド →
  BASIC の順に進みます）
- **詳細ログ** → シリアルコンソール（GPIO14=TXD / GPIO15=RXD、
  115200bps 8N1）に全ログが出ます。USB-UART変換アダプタがあれば、
  そこから原因が分かります（`config.txt` の `enable_uart=1` は
  このログのための設定です）
- **SDカード** → 32GB以下のカードを SD Memory Card Formatter や
  Raspberry Pi Imager でフォーマットしたものを推奨します。大容量
  カードのFAT32は、PCでは読めても Zero 2 W のブートで失敗すること
  があります。電源は PWR IN から 5V/2.5A 程度を推奨
- **ブート経路の切り分け** → 本リポジトリの CardputerZero 版カーネル
  （`boot/test/kernel8-cardputerzero.img`、または `boot/kernel8.img`）
  を同じカードに入れ替えて起動すると、ブートファイル（ファーム
  ウェア・config・DTB）が正常なら CardputerZero 版のタイトルが
  HDMI に表示されます。それも虹色のままなら、カーネル側ではなく
  カード／ブートファイル側に問題があります
- ファームウェアは Circle 51.1 が動作確認している版（2025-08-20
  ビルド、`circle/boot/Makefile` の固定コミット）に揃えてあります。
  新しすぎる公式ファームウェア（master 最新）での動作は未確認です

## ハードウェア割り当て

### 表示

- HDMI 640x480（32bpp）。BASIC の文字画面は 32x24 文字（8x8 フォント）
- `SWITCH` / `LCD` コマンドは CardputerZero 版の番号を踏襲しますが、
  本機は HDMI 固定です: `SWITCH 1` は常に成功、`SWITCH 0` /
  `SWITCH 2`（および `LCD 0` / `LCD 2`）は Illegal argument エラーに
  なります。引数なし `SWITCH` は HDMI を選択します

### キーボード

- USB キーボードのみ（OTG ホスト）。`KBD 0/1`（US/JA 配列）は
  CardputerZero 版と同じく microSD の `CPZB/KBD.TXT` に保存され、
  次回起動時に復元されます
- `BTN()` は USB キーボードの状態を見ます（CardputerZero 版と同じ）

### サウンド

- HDMI 音声 48kHz。`BEEP` / `PLAY`（MML 拡張含む）がそのまま使えます
- アナログ音声出力（3.5mm ジャック）は本移植では未対応です
  （GPIO12/13 を PWM 音声に使う Circle の
  `USE_PWM_AUDIO_ON_ZERO` 構成とは排他です。本移植ではこの2ピンを
  BASIC の PWM 用に割り当てています）

### GPIO（OUT / IN / PWM）

BASIC のポート 1〜16 は、40 ピンヘッダの空き GPIO を昇順に割り当てて
います（BCM 番号）。GPIO0/1（ID EEPROM）、GPIO2/3（I2C1）、
GPIO14/15（UART）はコマンド用に残してあります。

| BASIC ポート | GPIO | ヘッダ pin | 備考 |
|---|---|---|---|
| 1 | 4 | 7 | |
| 2 | 7 | 26 | |
| 3 | 8 | 24 | |
| 4 | 9 | 21 | |
| 5 | 10 | 19 | |
| 6 | 11 | 23 | |
| 7 | 12 | 32 | ハードウェア PWM チャンネル1 |
| 8 | 13 | 33 | ハードウェア PWM チャンネル2 |
| 9 | 16 | 36 | |
| 10 | 17 | 11 | |
| 11 | 18 | 12 | |
| 12 | 19 | 35 | |
| 13 | 22 | 15 | |
| 14 | 23 | 16 | |
| 15 | 26 | 37 | |
| 16 | 27 | 13 | |

- `OUT n,0/1` / `IN(n)` / `OUT 0,ビットマップ`（16ビット）が
  そのまま使えます。入力はプルアップ付きです
- `PWM` はポート 7/8 のみ（GPIO12/13、ハードウェア PWM）。
  出力周波数は 50Hz 固定で、`PWM ポート,パルス幅,周期` の
  パルス幅/周期の比をデューティ比として反映します
  （周期 2000（20ms）のとき `PWM 7,150` で 1.5ms のサーボパルス）。
  CardputerZero 版の PbHub と同じ「固定周波数・デューティ比」方式です
- `ANA()` は SoC に ADC が無いため常に 0 を返します
- `WS.LED` は何もしません（WS2812 のタイミング生成は未実装です）
- `CLO` は全ポートを入力（プルアップ付き）へ戻します
- `LED` コマンドは基板上の ACT LED（GPIO29、アクティブLow）を
  点灯させます。microSD アクセス時にも点滅するため、セーブ中は
  点滅が混ざります

### I2C（I2CR / I2CW）

- ヘッダのハードウェア I2C1（GPIO2=SDA / GPIO3=SCL、3番/5番ピン）。
  初期クロック 100kHz、`BPS ,<kHz>` で変更できます
- I2C1 を使う場合は `config.txt` 側の設定は不要です（ベアメタルで
  直接制御します）。基板には 1.8kΩ のプルアップが載っています

### UART（UART / BPS）

- GPIO14（TXD）/ GPIO15（RXD）、8番/10番ピン。初期 115200bps
- この UART はカーネルログ出力と共有です（CardputerZero 版の
  Grove UART と同じ仕様）。`BPS` でボーレートを変えるとログも
  同じレートになります
- `rxd` モード有効時、受信したバイトはキー入力に合流します

## CardputerZero 版との主な違い

| 項目 | CardputerZero 版 | 本移植（Pi Zero 2 W） |
|---|---|---|
| 表示 | 内蔵 LCD / HDMI / 外付け LCD | HDMI のみ |
| キーボード | 内蔵（TCA8418）+ USB | USB のみ |
| サウンド | ES8389 + I2S + スピーカー | HDMI 音声 |
| GPIO | PbHub（Grove）+ EXT 4ピン | ヘッダ GPIO 16本直接 |
| PWM | PbHub（固定周波数） | ポート7/8、50Hz 固定 |
| ANA() | PbHub ADC | 常に 0 |
| WS.LED | PbHub RGB | 何もしない |
| LED | キーボード SYM LED | ACT LED |
| バッテリー残量表示 | あり | なし（タイトルは表示のみ） |
| I2C | Grove | GPIO2/3 ヘッダ |
| UART | Grove | GPIO14/15 ヘッダ |
| SAVE/LOAD | CPZB/CPZBnn.TXT | 同じ（ファイル互換） |
| USR() / SLEEP | 常に 0 / 即復帰 | 同じ |
| DAC / MOTOR / IOT | 削除（Syntax error） | 同じ |

プログラム領域 8192 バイト（`?FREE()` で確認）など、コアの
仕様（PEEK/POKE アドレス含む）は CardputerZero 版と同一です。

## 制限事項

- `USR()` は常に 0 を返します／`SLEEP` は即時復帰します
- HDMI 音声はモニタ側が音声入力に対応している必要があります。
  対応していない場合も BASIC 自体は問題なく動きます（無音）
- GPIO2/3 を OUT/IN には割り当てていません（I2C1 専用）
- GPIO18/19 は将来の PWM 音声化のために空けてありますが、現状は
  BASIC ポート 11/12 として使えます（PWM 音声構成と併用する場合は
  `zero2-basic/io.h` と `kernel.cpp` のマップを変更してください）
- 外付け SPI LCD（CardputerZero 版の EXT LCD 相当）は未対応です
- ホスト PC なしで起動した場合も、起動音・表示は HDMI から得られます

## ライセンス

CardputerZero 版と同じ構成です（`LICENSE` が GPLv3 全文、
IchigoJam_BASIC コアは MIT、Circle は GPLv3、FatFs は ChaN の
許諾型）。ブートファームウェアのバイナリは Broadcom の
`LICENCE.broadcom` に従います（`licenses/LICENCE.broadcom`）。

「CardputerZero」「M5Stack」「Raspberry Pi」は各社の商標です。
本プロジェクトは各社の公式製品ではありません。
