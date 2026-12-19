# boot/ — SDカード用ファイル

ボードごとの microSD 用ファイル一式です。FAT32 でフォーマットした
カードの**ルート直下**に、対応するフォルダの中身をコピーして
ください（zip を展開してフォルダごとコピーしないこと）。

| フォルダ / zip | 対応ボード | カーネル |
|---|---|---|
| `zero2/`（`cpz-basic-zero2-sd.zip`） | Raspberry Pi Zero 2 W | `kernel8.img`（64ビット） |
| `zerow/`（`cpz-basic-zerow-sd.zip`） | Raspberry Pi Zero W（初代） | `kernel.img`（32ビット） |
| この階層の `config.txt` + `kernel8.img` | M5Stack CardputerZero | `kernel8.img`（64ビット、ファームは同梱なし） |

- Zero 2 W と初代 Zero W のカーネルは互換性がありません
  （初代 Zero W の ARM11 コアは 64 ビット非対応）
- `zero2/`・`zerow/` のブートファームウェア（`bootcode.bin` /
  `start.elf` / `fixup.dat` / 機種 DTB）は Raspberry Pi 公式のもの
  （Circle 51.1 の動作確認版に固定）で、`licenses/LICENCE.broadcom`
  （DTB は `licenses/COPYING.linux`）の条件で同梱しています
- CardputerZero 版のブートファームウェア（M5Stack 自家ビルド）は
  再配布条件が未公開のため同梱していません。公式 OS イメージから
  `bootcode.bin` / `start.elf` / `fixup.dat` /
  `bcm2710-rpi-cm0.dtb` を取り出して、この階層の
  `config.txt` + `kernel8.img` と合わせてカードに置いてください

## test/ — 起動切り分け用テストカーネル

起動しないときの切り分け用です（`test/README.txt` 参照）。
カードの `kernel8.img`（Zero 2 W）/ `kernel.img`（初代 Zero W）と
入れ替えて使用します。テスト後は元のカーネルに戻してください。
