# ROMと絵本を追加する

[← Picobrain](../README.md) · [導入と更新](install.md) · [操作ガイド](controls.md)

非圧縮のセガ・ピコ用ROM（`.BIN`、`.PCO`、最大4 MiB）をSDカードの `ROMS/PICO/` に置きます。絵本を付ける場合は、拡張子以外を揃えた `.PBK` を同じフォルダーへ置きます。

```text
ROMS/
└── PICO/
    ├── My Cartridge.BIN
    └── My Cartridge.PBK
```

本体で **ROM LIBRARY** を開き、ROMを選ぶと絵本も読み込みます。一覧は最大256件です。長い英数字の名前は先頭から表示し、日本語などの名前にはFATの短縮名を使います。

旧カードは `ROMS/PICO/` がない場合に `ROMS/` 直下を参照します。従来の絵本付きPCO1パックも扱い、同名の `.PBK` があればそちらを優先します。

## 見開き画像からPBKを作る

左右のページを1枚の画像にまとめます。Python 3とPillowがあるPCで、リポジトリのルートから次のように実行します。

```sh
python3 tools/pack.py --book "My Cartridge.PBK" --page 0=cover.png --page 1=spread01.jpg
```

ページ番号は0〜6です。指定のないページは白紙になります。[SD上でも読める手順](ROM-ADD.TXT)

## 付属デモ

| 作品 | 試せること |
| --- | --- |
| **Pico Spectrum** | ペンで映像の中心を動かし、**決定** またはページ送りで3種類の映像を切り替えます。 |
| **Pico Signal Relay** | 5つの映像パートと40秒のオリジナル曲を収録しています。**音声** をオンにして **決定** を押すと、曲と映像が先頭から始まります。 |

配布物には、この2本のROMと対応する絵本を収録しています。[デモのソースとビルド](../demos/BUILD.md)
