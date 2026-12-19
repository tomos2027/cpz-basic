# CPZ BASIC ZeroW（Raspberry Pi Zero W 初代向け）

**Raspberry Pi Zero W（初代、BCM2835・ARM11・32ビット）** 向けの
移植版です。ディレクトリは `zerow-basic/`、起動タイトルは
「CPZ BASIC ZeroW 1.0.0」、SDカードに置くファイルは **`kernel.img`**
（32ビット）です。

> **Zero 2 W とはカーネルに互換性がありません。** 初代 Zero W の
> ARM11 コアは 64 ビット（AArch64）命令を実行できないため、
> Zero 2 W 向けの `kernel8.img` はこのボードでは永久に虹色画面の
> ままになります。逆に本版の `kernel.img` は Zero 2 W では
> （[pi1] 条件なしでは）ロードされません。ボードに合わせて
> `boot/zerow/`（本版）と `boot/zero2/`（Zero 2 W 版）を
> 使い分けてください。

内容（画面・キーボード・サウンド・GPIO・保存）は Zero 2 W 版
（`docs/README-zero2.md`）と同じです。差分のみ記載します。

## Zero 2 W 版との差分

| 項目 | Zero 2 W 版 | 本版（Zero W） |
|---|---|---|
| カーネル | `kernel8.img`（64ビット） | `kernel.img`（32ビット） |
| SoC | BCM2710A1（ARMv8・4コア） | BCM2835（ARM11・1コア） |
| DTB | `bcm2710-rpi-zero-2(-w).dtb` | `bcm2708-rpi-zero-w.dtb` |
| ACT LED | GPIO29 | GPIO47 |
| ビルド | `configure -r 3` + `aarch64-none-elf-` | `configure -r 1` + `arm-none-eabi-` |
| Circle ツリー | `circle/` | `circle-rpi1/` |
| プラットフォームID（VER(1)） | 12 | 13 |

- GPIO 割り当て（OUT/IN ポート 1-16 → ヘッダ GPIO、PWM は
  ポート 7/8 の GPIO12/13）は Zero 2 W 版と同一です
- I2C1（GPIO2/3）・UART0（GPIO14/15）・SAVE/LOAD
  （CPZB/CPZBnn.TXT、他機種とファイル互換）も同一です
- 1コア/700MHz-1GHz のため、Zero 2 W より描画やサウンドが
  わずかに遅く感じることがありますが、仕様は同じです
- HDMI サウンド・USB OTG キーボード・microSD は Circle が
  Pi 1（Zero W 含む）で動作確認済みの経路を使います

## ビルド手順

ツールチェーンは **Arm GNU Toolchain 13.3.Rel1**
（`arm-none-eabi`、32ビット版）で確認しています。

```
./fetch_sources.sh
git clone circle circle-rpi1   # fetch_sources.sh の circle と同一版
export PATH=<arm-none-eabi toolchain>/bin:$PATH

cd circle-rpi1
./configure -r 1 -p arm-none-eabi-
./makeall
make -C addon/SDCard
make -C addon/fatfs
cd ..

cd zerow-basic
make          # → kernel.img
```

## 書き込み

`boot/zerow/` の中身（または `boot/cpz-basic-zerow-sd.zip`）を
FAT32 カードのルート直下へコピーしてください。構成は
`boot/zero2/` と同じ思想で、ファームウェア3点は Raspberry Pi
公式（Circle 51.1 確認版）です。

## 起動しないときの切り分け

`docs/README-zero2.md` の「起動しないときの切り分け」と同じです
（ACT LED の点滅確認、シリアルログ、テストカーネル）。`boot/test/`
のテストカーネルのうち、本ボードでは **`kernel32-` で始まる
32ビット版**を使用してください（`kernel8-` は Zero 2 W 用です）。
