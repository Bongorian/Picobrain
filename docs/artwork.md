# Picobrainのロゴ

[添付されたPicobrainのロゴ](../assets/logo.png)を、起動画面、メニュー、SDに収録するWindows CE用アイコンに使います。

`python3 tools/icon.py` は、このPNGから32×32のICOと起動画面用の448×130 RGB565を生成します。ロゴは縦横比を保ち、透過部分にロゴと同じ黄色を敷きます。再生成にはPillowが必要です。通常ビルドでは収録済みのファイルを使います。

下段のPADは実機の写真を参考に、濃い青紫と淡いグレーのドットを組み合わせています。外枠にはロゴの黄色を使っています。[HPC-0008の実機写真](https://auctions.yahoo.co.jp/jp/auction/1120733997) [セガ・ピコの比較写真](https://commons.wikimedia.org/wiki/File:Kids_Computer_Pico-01.jpg)
