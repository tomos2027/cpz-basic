# CPZ BASIC ZeroW / Zero2 修正点一覧

CardputerZero 版（`cardputerzero-basic/`、同梱の `boot/kernel8.img`）
から、Raspberry Pi Zero W / Zero 2 W 向けに移植・修正した内容の
記録です。

## 1. 新規に追加したターゲット

| ディレクトリ | 対象ボード | カーネル | ビルド |
|---|---|---|---|
| `zero2-basic/` | Raspberry Pi Zero 2 W（BCM2710A1） | `kernel8.img`（64ビット） | Circle `configure -r 3 -p aarch64-none-elf-`、ツリー `circle/` |
| `zerow-basic/` | Raspberry Pi Zero W 初代（BCM2835・ARM11） | `kernel.img`（32ビット） | Circle `configure -r 1 -p arm-none-eabi-`、ツリー `circle-rpi1/` |

Circle は同一コミット（51.1.1、`fetch_sources.sh` 固定版）を
2つのツリーで別設定ビルドしています。**初代 Zero W の ARM11
コアは AArch64 非対応のため、64 ビットカーネルは原理的に動かず、
32 ビット版の追加が必要でした**（これが「虹色のまま起動しない」
現象の根本原因）。

## 2. 削除した CardputerZero 固有のハードウェア対応

CardputerZero 本体にしか存在しないデバイスのドライバを、
カーネル（`kernel.cpp` / `kernel.h`）から削除しました。

- M5IOE1 I/O エキスパンダ（I2C 0x4F）— READY 書き込み、
  LCD リセット・バックライト PWM、LED、5V/EXT 電源制御
- TCA8418 内蔵キーボードスキャナ（5x10 マトリクス）と
  修飾キー（shift/sym/fn）ラッチ処理（`ijb.cpp` の mkb_* 一式）
- ST7789v3 内蔵 LCD（SPI0）と ILI9341 / ST7796 外付け LCD、
  SWITCH/LCD による表示切替・バックライト制御
- ES8389 コーデック初期化（Linux ドライバ由来のレジスタ列）+
  I2S ストリーム + AW8737A スピーカーアンプ
- Grove コネクタ（UART/I2C 切替 GPIO4）と M5Stack PbHub
  （I2C 0x61）経由の IN/OUT/PWM/ANA/WS.LED（`grove.h` を廃止）
- TI BQ27220 電池残量計（`plat_battery_percent()` は常に -1 を
  返し、タイトルにバッテリー表示を出さない）

## 3. 新規に実装したプラットフォーム層

### 3.1 40ピンヘッダ GPIO（`io.h` + `kernel.cpp` の plat_gpio_*）

- BASIC ポート 1〜16 = ヘッダの空き GPIO を昇順に割当
  （1=4, 2=7, 3=8, 4=9, 5=10, 6=11, 7=12, 8=13, 9=16, 10=17,
  11=18, 12=19, 13=22, 14=23, 15=26, 16=27）。
  GPIO0/1（ID EEPROM）・2/3（I2C1）・14/15（UART）は回避
- 入力は全ポートプルアップ付き。OUT のビットマップ形式
  （`OUT 0,n`）は 16 ビットそのまま
- 範囲外ポートは CardputerZero の PbHub 未接続時と同じく
  無視（エラーにしない）

### 3.2 ハードウェア PWM

- ポート 7/8（GPIO12/13）のみ。Circle の `CPWMOutput` を使用
- PWM クロック 19.2MHz/192 = 100kHz、レンジ 2000 で
  **出力 50Hz 固定**。`PWM ポート,パルス幅,周期` の比を
  デューティ比に反映（PbHub 方式と同じ）
- 遅延初期化（初回 PWM コマンドで Start）、CLO でピンを
  入力へ戻し PWM から切り離す

### 3.3 HDMI サウンド（`kernel.cpp` の SoundInit/SoundService）

- ES8389+I2S に代えて Circle の `CHDMISoundBaseDevice`
  （DMA モード、48kHz）を採用。モニタ/TV のスピーカーから出る
- PCM パンプ契約（`ijb_sound_fill()` → `Write()`）は
  CardputerZero 版と同一。BASIC 側のシンセサイザ（`sound.h`、
  MML 拡張 `@`/`V` 含む）は無変更で流用
- DMA チャンクは IEC958 ブロック単位の制約があるため
  **384 の倍数**（1920 ワード = 960 フレーム = 20ms）に設定
- Start 失敗（音声非対応モニタ等）はログして継続

### 3.4 I2C / UART / LED

- `I2CR`/`I2CW` はヘッダの I2C1（GPIO2/3）へ直接。
  Grove モード切替は不要になったため廃止（`i2c.h` を簡素化）
- `UART`/`BPS` は GPIO14/15 の PL011（カーネルログと共有。
  CardputerZero の Grove UART と同じ仕様）。受信はキー入力に合流
- `LED` コマンドは ACT LED（Zero W: GPIO47 / Zero 2 W: GPIO29）。
  Circle の `CActLED` が機種差を吸収

### 3.5 表示（`display.h`）

- LCD ミラーは本体では常に無効（`plat_lcd_ready()` が常に 0）。
  HDMI 描画（`plat_render`）は CardputerZero 版と同一
- `SWITCH 1` のみ HDMI で常に成功、0/2 は Illegal argument
  エラー。引数なし `SWITCH`/`LCD` は HDMI を選択

## 4. 起動診断の追加（今回のデバッグで追加）

**CBootLogDevice**（`kernel.cpp`）— Circle ロガーの出力先として、
シリアルへのミラーに加え、フレームバッファ確保後から BASIC 画面
表示までの間、起動ログを HDMI 画面（8x8 ASCII フォント、
IchigoJam コアフォントから抽出）に描画します。

- フレームバッファ確保の瞬間に虹色スプラッシュを黒で消すため、
  「カーネルが動いたか」「どこで止まったか」が画面で分かる
- BASIC 側は `plat_bootlog_hide()`（`ichigojam_init()` 冒頭で呼出）
  で画面を引き継ぐ
- assert 失敗時のメッセージも画面に出る（BASIC 起動前であれば）

## 5. 堅牢化（デバッグ中の修正）

- **USB 初期化失敗を非致命化**: CardputerZero 版では
  `CUSBHCIDevice::Initialize()` 失敗で halt していたのを、
  警告ログして BASIC まで進むよう変更（I2C/EMMC と同じ方針）
- **PWM ピンの代替機能バグ修正**: GPIO12/13 の PWM 出力は
  ALT0（BCM2835/2837 共通）が正しく、当初実装した ALT5 では
  出力されないため修正（両ポート）
- **ファームウェアを Circle 51.1 検証版に固定**:
  `circle/boot/Makefile` の固定コミット
  （0641c5bf、2025-08-20 ビルド）の `bootcode.bin` / `start.elf` /
  `fixup.dat` と機種 DTB を `boot/zerow/` / `boot/zero2/` に同梱。
  最初に使った master 最新版では未確認のため差し替え
- **`config.txt`**: `arm_64bit=0/1`、`kernel=kernel.img/kernel8.img`、
  `kernel_address=0x80000`（64ビットのみ）、`enable_uart=1`
  （シリアルログ安定化）を機種ごとに整備

## 6. BASIC コアまわりの変更

- `config.h`: プラットフォーム ID `PLATFORM_RPIZEROW 13` /
  `PLATFORM_RPIZERO2 12`（`VER(1)` で確認可）。起動タイトルを
  「CPZ BASIC ZeroW 1.0.0」/「CPZ BASIC Zero2 1.0.0」に変更
- `ijb.cpp`: 内蔵マトリクスキーボード処理（mkb_*）を削除、
  UART 受信の Grove モード判定を撤去（受信は常に UART0 から）。
  その他（キー変換、かな、60Hz タイマ、REPL）は無変更
- `keyboard.h`: Grove モード切替呼出を削除。KBD の microSD
  永続化（`CPZB/KBD.TXT`）はそのまま
- `storage.h` / `sound.h` / `system.h` / `mainc_funcs.h` / `usr.h` /
  `basic.h` / `ram.h` / `psg.h` / `tokens_v1.5.h`: CardputerZero 版
  からの無変更コピー（プログラム領域 8192 バイト、MML 拡張、
  LCD エイリアス含む）

## 7. 配布物

| パス | 内容 |
|---|---|
| `boot/zerow/` | 初代 Zero W 用 SD ファイル一式（`kernel.img` 含む） |
| `boot/zero2/` | Zero 2 W 用 SD ファイル一式（`kernel8.img` 含む） |
| `boot/cpz-basic-zerow-sd.zip` / `boot/cpz-basic-zero2-sd.zip` | 上記の zip 版 |
| `boot/test/` | 切り分け用テストカーネル（32/64ビット両方 + 手順書） |
| `docs/README-zerow.md` / `docs/README-zero2.md` | 移植版の技術文書 |
| `docs/CPZ-BASIC-ZeroW-マニュアル.md` | ユーザーマニュアル（本書の操作編） |

## 8. デバッグの経緯（参考）

1. Zero 2 W 想定で 64 ビット版を作成 → 実機が虹色のまま
2. 起動診断画面・シリアルログ・テストカーネルを整備して切り分け
   → シリアル無応答・ACT LED 無点滅＝カーネル未実行
3. Raspberry Pi OS（Imager が自動で 32 ビット版を書き込む）は
   動作するが、**ボードが初代 Zero W と判明**
   → ARM11 は 64 ビット不可、32 ビット版（RASPPI=1）を新規作成
4. `boot/zerow/` + `kernel.img` で起動確認

初心者向けの落入りどころとして、「初代 Zero W」と「Zero 2 W」は
名前が似ているが SoC・命令セット・カーネルが完全に異なる、という
点が本件の本質です。ボード確認は動作する OS 上で
`cat /proc/device-tree/model` で行えます。
