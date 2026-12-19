# CPZ BASIC ZeroW マニュアル

Raspberry Pi Zero W（初代）／Raspberry Pi Zero 2 W 向け
CPZ BASIC ユーザーマニュアル

対象バージョン: CPZ BASIC ZeroW 1.0.0 / CPZ BASIC Zero2 1.0.0

---

## 1. はじめに

本プロジェクトは、M5Stack CardputerZero 向けベアメタル BASIC
「CPZ BASIC」（`cardputerzero-basic/`）を、**通常の Raspberry Pi
Zero シリーズ**で動くように移植したものです。BASIC 本体は
jig.jp 公式の IchigoJam_BASIC コア（MIT ライセンス）をそのまま使い、
土台は Circle（GPLv3）ベアメタルフレームワークです。

| ボード | 起動タイトル | カーネル | ビット | ディレクトリ | SDカードファイル |
|---|---|---|---|---|---|
| Raspberry Pi Zero W（初代） | CPZ BASIC ZeroW 1.0.0 | `kernel.img` | 32ビット | `zerow-basic/` | `boot/zerow/` |
| Raspberry Pi Zero 2 W | CPZ BASIC Zero2 1.0.0 | `kernel8.img` | 64ビット | `zero2-basic/` | `boot/zero2/` |

> **重要: 両ボードでカーネルに互換性はありません。** 初代 Zero W の
> ARM11 コアは 64 ビット（AArch64）命令を実行できないため、
> Zero 2 W 用の `kernel8.img` は初代 Zero W では永久に虹色画面の
> ままになります。逆に本版の `kernel.img`（32ビット）を Zero 2 W に
> 置いても起動しません。必ずボードに合う方を使用してください。

両版の機能は同一です。本マニュアルでは Zero W 版を基準に記載し、
Zero 2 W 版との差分はその都度注記します。

---

## 2. 準備（SDカードの作成）

### 2.1 必要なもの

- Raspberry Pi Zero W（初代）または Zero 2 W
- microSD カード（**32GB 以下を推奨**。FAT32 でフォーマット。
  SD Memory Card Formatter や Raspberry Pi Imager を使用）
- HDMI モニタ（micro HDMI - HDMI 変換アダプタ／ケーブル）
- USB キーボード（**micro USB OTG 変換アダプタ**経由で接続）
- （デバッグ用）USB-UART 変換アダプタ（3.3V系）

### 2.2 ファイルのコピー

配布の zip（`boot/cpz-basic-zerow-sd.zip` /
`boot/cpz-basic-zero2-sd.zip`）を展開し、**中のファイルを
カードのルート直下に**コピーします。zip の展開フォルダごと
コピーしないでください（カードのドライブを開いて、
config.txt などがすぐ見える状態が正です）。

Zero W 版の構成（バイト数で照合してください）:

| ファイル | サイズ | 内容 |
|---|---|---|
| `kernel.img` | 333,744 | CPZ BASIC ZeroW 本体（32ビット） |
| `bootcode.bin` | 52,624 | Raspberry Pi 公式ファームウェア |
| `start.elf` | 3,023,264 | 〃（Circle 51.1 動作確認版） |
| `fixup.dat` | 7,365 | 〃 |
| `bcm2708-rpi-zero-w.dtb` | 31,837 | ボード識別用 DTB |
| `config.txt` | 796 | 起動設定 |
| `INSTALL.txt` | 2,488 | 簡易手順メモ（無くても動作可） |

Zero 2 W 版は `kernel8.img`（360,312 バイト）と
`bcm2710-rpi-zero-2(-w).dtb` に置き換わる以外は同じ構成です。

### 2.3 config.txt の内容

```
arm_64bit=0        # Zero 2 W 版では arm_64bit=1
initial_turbo=0
enable_uart=1
kernel=kernel.img  # Zero 2 W 版では kernel=kernel8.img と kernel_address=0x80000
```

`enable_uart=1` はシリアルコンソールのログを安定させる設定です。

### 2.4 接続と起動

1. microSD を本体に挿入
2. HDMI モニタを接続
3. USB キーボードを OTG アダプタで接続
4. PWR IN 端子に 5V/2.5A 程度の電源を接続して起動

---

## 3. 起動の流れと画面

電源投入後、次の順で進みます。

1. **ACT LED（緑色の小さいLED）が5回点滅** — カーネルが実行を
   開始した合図（ログ出力より前に行われます）
2. **画面が黒に切り替わり、左上に白い起動ログ** — フレーム
   バッファの確保に成功した合図。以下の順で1行ずつ追加されます:
   `frame buffer ready (640x480)` → `I2C1 ready` →
   `USB host ready` → `microSD controller ready` →
   `HDMI sound started` → `starting BASIC`
3. **タイトル画面「CPZ BASIC ZeroW 1.0.0」+ `OK`** — BASIC 起動

警告（Warning）が出ても、赤いエラーが出ない限り動作には
影響しません（例: `USBHCI initialize failed, keyboard disabled`
は USB キーボードが使えないことを示すだけです）。

---

## 4. キーボード操作

- **配列**: 初期値は US。`KBD 1` で JIS（かな）配列に切り替え。
  選択は microSD の `CPZB/KBD.TXT` に保存され、次回起動時に
  復元されます。`VER(2)` で現在の配列（0:US / 1:JA）を確認可
- **かな入力**: `Ctrl+Space`（または `Ctrl+Shift`）でかなモードを
  トグル。ローマ字→かな変換（romajikana）が働きます
- **CapsLock**: キャプスロックキーで英大小をトグル
- **ファンクションキー**:

| キー | 動作 |
|---|---|
| F1 | 画面クリア（CLS） |
| F2 | `LOAD` を入力 |
| F3 | `SAVE` を入力 |
| F4 | `LIST` を実行 |
| F5 | `RUN` を実行 |
| F6 | `?FREE()` を実行 |
| F7 | `OUT0` を入力 |
| F8 | `VIDEO1` を入力 |
| F9 | `FILES` を入力 |
| F10 | `SWITCH` を入力 |
| F11 | 画面クリア |
| F12 | 行削除 |

- **プログラムの停止**: 実行中に `Esc` キーで停止
- **再起動**: `Ctrl+Alt+Del`、または `RESET` コマンド

---

## 5. BASIC の基本

- 画面: 32列 × 24行のテキスト（8x8フォント）。HDMI 640x480 に
  2倍表示
- **プログラム領域: 8192 バイト**（`?FREE()` で確認）。
  通常の IchigoJam（1KB）の8倍あります
- 保存: `SAVE n` / `LOAD n`（n = 0〜99）。カードの `CPZB` フォルダに
  `CPZB00.TXT`〜`CPZB99.TXT` という**テキスト形式**で保存されるため、
  PC のテキストエディタで直接編集できます
- CardputerZero 版・他の CPZ BASIC 機種と**保存ファイルは互換**
  です（同じ microSD を差し替えるだけでプログラムを持ち運べます）
- `FILES` で保存一覧を表示
- 行番号の入力で編集、`LIST` で確認、`RUN` で実行

IchigoJam 標準コマンド（CLS, LOCATE, INPUT, IF, FOR, GOTO,
鈎括弧文字列, 配列, PCG など）は公式の IchigoJam BASIC 1.6 相当
（VERSION15 定義）がそのまま使えます。

---

## 6. ハードウェアリファレンス

### 6.1 GPIO（OUT / IN / CLO）

BASIC のポート 1〜16 は、40ピンヘッダの空き GPIO に割り当てて
あります（BCM 番号。**Zero W / Zero 2 W どちらも同一の割り当て**）。
GPIO0/1（ID EEPROM）、GPIO2/3（I2C）、GPIO14/15（UART）は
コマンド用に残してあります。

| ポート | GPIO | ヘッダピン | 備考 |
|---|---|---|---|
| 1 | 4 | 7 | |
| 2 | 7 | 26 | |
| 3 | 8 | 24 | |
| 4 | 9 | 21 | |
| 5 | 10 | 19 | |
| 6 | 11 | 23 | |
| 7 | 12 | 32 | **ハードウェア PWM チャンネル1** |
| 8 | 13 | 33 | **ハードウェア PWM チャンネル2** |
| 9 | 16 | 36 | |
| 10 | 17 | 11 | |
| 11 | 18 | 12 | |
| 12 | 19 | 35 | |
| 13 | 22 | 15 | |
| 14 | 23 | 16 | |
| 15 | 26 | 37 | |
| 16 | 27 | 13 | |

電源ピン: 3.3V = 1/17番、5V = 2/4番、GND = 6/9/14/20/25/30/34/39番。
I2C = 3/5番（GPIO2/3）、UART = 8/10番（GPIO14/15）。

- `OUT n,1` / `OUT n,0` — ポート n（1〜16）を 3.3V 系の出力に。
  範囲外のポートは無視されます（エラーにはなりません）
- `OUT 0,ビットマップ` — ビット0=ポート1〜ビット15=ポート16 を
  一括出力
- `IN(n)` / `?IN()` — 入力。全ポート**プルアップ付き入力**が初期状態
  （開放時は 1 を読みます）。出力に設定したポートは出力状態を返します
- `CLO` — 全ポートを入力（プルアップ付き）へ戻す

**接続の注意**: すべて 3.3V ロジックです。5V 系の機器を直結
しないでください。LED などは電流制限抵抗（330Ω程度）を入れて
ください。駆動能力は各ピン数mA〜十数mA程度にとどめてください。

### 6.2 PWM（サーボ・明るさ調整）

- `PWM ポート,パルス幅,周期` — **ポート 7 / 8 のみ**
  （GPIO12/13、ハードウェア PWM チャンネル1/2）
- 出力周波数は **50Hz 固定**で、パルス幅/周期の比をデューティ比
  として反映します（CardputerZero 版の PbHub と同じ方式）
- 引数は 0.01 ミリ秒単位。周期を省略すると 2000（20ミリ秒）
  なので、`PWM 7,150` で 1.5ms の標準サーボパルスが出ます
  （`PWM 7,150,2000` と同義）
- 周期に別の値を指定しても出力周波数は 50Hz のままで、
  デューティ比だけが変わります

### 6.3 ANA()（アナログ入力）

`ANA(n)` は常に 0 を返します。BCM2835 / BCM2710A1 ともに
SoC に ADC がないためです（エラーにはなりません）。

### 6.4 WS.LED

`WS.LED` は何もしません（WS2812 のタイミング生成は未実装）。
WS2812 を使いたい場合は、IchigoJam 本体や CardputerZero 版を
ご利用ください。

### 6.5 I2C（I2CR / I2CW / BPS）

- ヘッダの **I2C1（GPIO2=SDA / GPIO3=SCL、3番/5番ピン）** に
  接続します。基板上に 1.8kΩ のプルアップが載っています
- 初期クロック 100kHz。`BPS ,<数>` の第2引数でクロックを
  変更できます（単位 kHz。例: `BPS ,400`）
- `I2CR(アドレス,送信アドレス,長さ,受信アドレス,長さ)` /
  `I2CW(...)` の書式は IchigoJam 標準どおりです
- 内蔵デバイスは無いため、アドレスの自由度はフルです
  （0x00〜0x7F）

### 6.6 UART（UART / BPS）

- **GPIO14 = TXD（8番ピン）/ GPIO15 = RXD（10番ピン）**、
  初期 115200bps 8N1
- `UART 送信設定,受信設定`、`BPS 速度` で設定（書式は標準どおり）。
  速度変更はカーネルログ出力にも適用されます
- 受信（`UART ,1` 状態）では受信文字がキー入力に合流します
- **注意**: この UART はカーネルのログ出力と共有です。
  起動時のログ（英語）も同じピンから出ます

### 6.7 LED

`LED 1` / `LED 0` で基板上の **ACT LED** を点灯/消灯します。
microSD アクセス時にも点滅するため、セーブ中は点滅が混ざります。
（Zero W: GPIO47 / Zero 2 W: GPIO29。いずれもアクティブLow）

### 6.8 サウンド（BEEP / PLAY）

- **HDMI 音声**（48kHz ステレオ）で鳴ります。モニタ／TV の
  スピーカーから出力されます（アナログ出力は非対応）
- 音色はウェーブテーブル合成（倍音＋ADSR エンベロープ）。
  CardputerZero 版と同じシンセサイザです
- MML 拡張（本移植独自）:
  - `@` + 文字で楽器切替: `@V` ヴァイオリン、`@F` フルート、
    `@P` ピアノ、`@O` オルガン、`@S` 矩形波、`@G` ギター、
    `@D` ドラム、`@K` キック、`@H` ハイハット
  - `V` + 数字（0〜15）で音量。`V10` が標準の大きさ
  - いずれも PLAY をまたいで保持され、BEEP にも効きます
  - 例: `PLAY "@V V12 CDE"`（ヴァイオリン、音量12）

### 6.9 表示（SWITCH / LCD / VIDEO）

- 表示は **HDMI 640x480 のみ**です
- `SWITCH 1` は常に成功。`SWITCH 0` / `SWITCH 2`
  （CardputerZero の内蔵LCD / 外付けLCDに相当）は
  **Illegal argument エラー**になります。引数なし `SWITCH` は
  HDMI を選択します
- `LCD` コマンドは CardputerZero の番号体系を踏襲しますが、
  `LCD 1` のみ HDMI を選択し、`LCD 0` / `LCD 2` はエラーです
- `VIDEO 0`（表示停止）を指定しても画面は消えません
  （HDMI 出力は常にオン。`VIDEO 1`〜`4` の拡大・反転は動作します）

---

## 7. CardputerZero 版との違い

| 項目 | CardputerZero 版 | 本移植 |
|---|---|---|
| 表示 | 内蔵LCD / HDMI / 外付けLCD | HDMI のみ |
| キーボード | 内蔵（TCA8418）+ USB | USB のみ（OTG） |
| サウンド | ES8389コーデック+スピーカー | HDMI 音声 |
| GPIO | PbHub（Grove 6ch）+ EXT 4ピン | ヘッダ GPIO 16本直接 |
| PWM | PbHub（固定周波数） | ポート7/8、50Hz 固定 |
| ANA() | PbHub ADC | 常に 0 |
| WS.LED | PbHub RGB | 何もしない |
| LED | キーボード SYM LED | ACT LED |
| バッテリー残量表示 | あり | なし |
| I2C | Grove | GPIO2/3 ヘッダ |
| UART | Grove | GPIO14/15 ヘッダ |
| SAVE/LOAD | CPZB/CPZBnn.TXT | **同一（ファイル互換）** |
| USR() / SLEEP | 常に 0 / 即復帰 | 同じ |
| DAC / MOTOR / IOT | 削除（Syntax error） | 同じ |
| PEEK/POKE のLIST領域後ろのアドレス | #2C02〜 | 同じ |

プログラム領域 8192 バイト、起動タイトルの形式、コアの仕様は
CardputerZero 版と同一です。CardputerZero 向けのプログラムのうち、
Grove/PbHub・内蔵LCD・バッテリー表示に依存しないものは
そのまま動きます。

---

## 8. 制限事項

- `USR()` は常に 0 を返します（マシン語呼び出し非対応）
- `SLEEP` は即時に戻ります
- `ANA()` は常に 0、`WS.LED` は無動作
- 表示は HDMI のみ（外付け SPI LCD は非対応）
- アナログ音声出力（3.5mm）は非対応（サウンドは HDMI のみ）
- GPIO は 3.3V ロジック。5V 系を直結しないこと
- PWM は 50Hz 固定（ポート 7/8 のみ）

---

## 9. トラブルシューティング

### 9.1 起動しない

**まず ACT LED を観察**してください。本移植のカーネルはログ出力より
前に ACT LED を5回点滅させます。

| 症状 | 意味 / 対処 |
|---|---|
| 虹色の画面のまま（黒くならない） | カーネルが実行されていない。→ カード直下にファイルがあるか、バイト数が合うか、`config.txt` の内容、ボードに合うカーネルか（初代 Zero W = kernel.img / Zero 2 W = kernel8.img）を確認 |
| ACT LED が点滅しない | カーネル未実行。→ `boot/test/` のテストカーネルで切り分け（下記） |
| 黒い画面のまま止まる | カーネルは動いているが途中で停止。→ 画面に表示されている**起動ログの最下行**が停止位置 |
| タイトルは出るがキーが効かない | USB キーボードが認識されていない。→ OTG アダプタ・キーボードの相性を確認。起動ログに `USBHCI initialize failed` が出ていないか確認 |

### 9.2 切り分けテストカーネル（`boot/test/`）

カードはそのままに、テストカーネルを `kernel.img`（初代 Zero W）/
`kernel8.img`（Zero 2 W）の名前で差し替えて起動します。

| ファイル | 成功時の見た目 |
|---|---|
| `kernel32-ledtest.img` / `kernel8-ledtest.img` | ACT LED が10回点滅を繰り返す（依存なしの最小カーネル） |
| `kernel32-usbkbdtest.img` / `kernel8-usbkbdtest.img` | Circle ロゴ + USB キーボードのデモ |
| `kernel8-cardputerzero.img` | CardputerZero 版カーネルのタイトル（Zero 2 W 用） |

**初代 Zero W では必ず `kernel32-` を使用**してください
（`kernel8-` は動きません）。

### 9.3 シリアルコンソール

USB-UART 変換アダプタ（3.3V系）でログを確認できます:

- アダプタ **RX** ← ヘッダ 8番ピン（GPIO14 = TXD）
- アダプタ **GND** ← ヘッダ 6番ピンなど
- 115200bps 8N1（TX のみ接続で受信可能）

全起動ログと警告がここに出ます。

### 9.4 ボードの確認

動作する Raspberry Pi OS 上で次を実行するとボード型が確定します:

```
cat /proc/device-tree/model
```

### 9.5 よくある質問

- **SAVE がエラーになる**: カードが FAT32 か、書き込み保護が
  OFF か確認。`CPZB` フォルダは初回 SAVE/LOAD 時に自動作成
  されます
- **音が鳴らない**: モニタ側が HDMI 音声に対応しているか確認。
  対応していない場合も BASIC 自体は問題なく動きます
- **GPIO が反応しない**: `OUT` の後 `IN()` は出力状態を返します。
  外部回路を付ける前に `OUT 1,1` → ピン7番（GPIO4）をテスターで
  測定して 3.3V になるか確認してください

---

## 10. ビルド手順（ソースから）

ツールチェーン: **Arm GNU Toolchain 13.3.Rel1**
- Zero W 版: `arm-none-eabi`（32ビット版）
- Zero 2 W 版: `aarch64-none-elf`（64ビット版）

```
./fetch_sources.sh
git clone circle circle-rpi1   # Zero W 版用 Circle（同一コミット）
export PATH=<toolchain>/bin:$PATH

# --- Zero W 版（32ビット）---
cd circle-rpi1
./configure -r 1 -p arm-none-eabi-
./makeall
make -C addon/SDCard && make -C addon/fatfs
cd ../zerow-basic && make    # → kernel.img

# --- Zero 2 W 版（64ビット）---
cd ../circle
./configure -r 3 -p aarch64-none-elf-
./makeall
make -C addon/SDCard && make -C addon/fatfs
cd ../zero2-basic && make    # → kernel8.img
```

できたカーネルを `boot/zerow/` または `boot/zero2/` にコピーして
からカードへ書き込んでください。

---

## 11. ライセンス

CardputerZero 版と同じ構成です。

| 要素 | ライセンス |
|---|---|
| 本移植のプラットフォーム層 | GPLv3（`LICENSE`） |
| IchigoJam_BASIC コア | MIT（`licenses/LICENSE-MIT-IchigoJam.txt`） |
| Circle | GPLv3 |
| FatFs | ChaN の許諾型（`licenses/LICENSE-FatFs.txt`） |
| Raspberry Pi ブートファームウェア | LICENCE.broadcom（`licenses/LICENCE.broadcom`） |

「Raspberry Pi」は Raspberry Pi Ltd の商標です。本プロジェクトは
各社の公式製品ではありません。
