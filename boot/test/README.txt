起動切り分け用テストカーネル（Raspberry Pi Zero 2 W / Zero W）
==============================================================

【ボードの見分け方】使用するテストカーネルのビット数が違います。
  - Raspberry Pi Zero 2 W → kernel8-*.img（64ビット）を
    「kernel8.img」の名前でコピー（カードは boot/zero2/ の内容）
  - Raspberry Pi Zero W（初代）→ kernel32-*.img（32ビット）を
    「kernel.img」の名前でコピー（カードは boot/zerow/ の内容）
  - kernel8-cardputerzero.img は 64 ビット版の CardputerZero
    カーネル（Zero 2 W / Zero 2 W 系統のボード用。初代 Zero W
    では動きません）

カードには対応する boot/zero2/ または boot/zerow/ の内容
（ファームウェア・config.txt・INSTALL.txt）を入れた状態で、
下記のいずれかのファイルをコピーして起動し、
ACT LED（緑色の小さいLED）の点滅を観察してください。
テストが終わったら本来のカーネルに戻してください。

【テスト1】kernel8-ledtest.img / kernel32-ledtest.img （Circle素のサンプル 01-gpiosimple）
  依存なし（GPIOとシステムタイマだけ）。起動に成功すれば
  ACT LED が 10回点滅（約7秒、0.2秒点灯/0.5秒消灯）して繰り返す。
  → 点滅すれば: ブート経路（ファームウェア/config/DTB/カード）は正常。
     CPZ BASIC Zero2 の kernel8.img に戻したときに動かないなら
     カーネル側の問題 → シリアルログを確認。
  → 点滅しなければ: カーネルが実行されていない。テスト2へ。

【テスト2】kernel8-usbkbdtest.img / kernel32-usbkbdtest.img （Circle素のサンプル 08-usbkeyboard）
  USBキーボード接続済みで起動。成功すれば HDMI に Circle の
  ロゴとキー入力のデモが出る。

【テスト3】kernel8-cardputerzero.img （CardputerZero 版カーネル、64ビット）
  Zero 2 W でのみ使用。成功すれば HDMI に「CPZ BASIC 1.0.0」の
  タイトルが出る（内蔵キーボード/LCD等のデバイスは無いので
  画面はタイトルのみ）。

ACT LED の観察ポイント（本リポジトリのカーネル共通）:
  CPZ BASIC Zero2 / CardputerZero 版のカーネルは、起動直後
  （ログ出力より前）に ACT LED を5回点滅させます。
  電源投入時に一切点滅しない → カーネルが実行されていない。

テスト1で点滅しない場合の確認事項:
  1. config.txt がカードのルート直下にあり、内容が本リポジトリの
     ものと一致しているか（arm_64bit=1 / kernel_address=0x80000 /
     kernel=kernel8.img の行を確認）
  2. kernel8.img の名前・場所（ルート直下、拡張子まで正確か）
  3. SDカード: 32GB以下のカードを SD Memory Card Formatter か
     Raspberry Pi Imager でフォーマットしたものを推奨
     （大容量カードのFAT32は、PCでは読めても Zero 2 W の
      ブートで失敗することがあります）
  4. 電源: PWR IN 端子から十分な容量の5V/2.5A程度を供給
  5. 上記でダメな場合、CardputerZero 用 OS カードから
     bootcode.bin / start.elf / fixup.dat / bcm2710-rpi-cm0.dtb を
     取り出し、config.txt と kernel8.img（テスト1）は本リポジトリの
     ものを維持して差し替えてみる（M5Stack 自家ビルドの
     ファームウェアでの起動確認。 bcm2710-rpi-zero-2*.dtb は
     削除して試す）

シリアルコンソール（全テスト共通の詳細ログ）:
  GPIO14 (TXD, ヘッダ8番ピン) ← USB-UART変換アダプタの RX
  GND (ヘッダ6番・9番等)      ← アダプタの GND
  115200bps 8N1。TX のみでログ受信は可能（RX未接続でも可）。
