# Picobrain

<img src="assets/icon.png" width="96" alt="見開きの本とミント色のペンを組み合わせたPicobrainのアイコン">

**SHARP Brain PW-SH5 で遊ぶ、セガ・ピコのベアメタルエミュレーター。**

キーボードを左、縦にしたディスプレイを右にして持ちます。上段はゲーム映像、中央は絵本の見開き、下段はタッチパネル。絵本と下段のどちらにもペンで直接触れられます。

[SDイメージを入手](https://github.com/Bongorian/Picobrain/releases) · [起動手順](#起動) · [手持ちのカートリッジを使う](#手持ちのカートリッジを使う) · [ビルド](#ビルドと検証)

<img src="docs/boot.png" width="226" alt="ロゴとカートリッジ確認を表示する起動画面"> <img src="docs/preview.png" width="226" alt="上段のゲーム画面、中央の見開き、下段のペン位置を表示する診断画面">

起動画面と、付属の診断カートリッジをARM926エミュレーションで動かした画像です。

## 起動

1. [Releases](https://github.com/Bongorian/Picobrain/releases) から `Picobrain-SD.zip` を入手します。展開した `Picobrain-SD.img` のSHA-256は、同梱の `Picobrain-SD.img.sha256` で照合できます。
2. イメージをディスクイメージ書き込みツールで、消去してよいmicroSDHCカードの**デバイス全体**に書き込みます。カードの既存データは消去されます。
3. カードを挿し、純正メニューで **ホーム → アクセサリー → 追加コンテンツ → 追加アプリ・動画 → カード → Picobrain** を選びます。
4. 起動画面でカートリッジを確認します。`STORY.BIN` が未配置なら診断カートリッジで起動します。ファイルに問題がある場合も、診断カートリッジが使えれば **STORY ERROR / DEMO** と表示して続行します。
5. 純正環境に戻るには、本体背面の **RESET** を押します。

## 操作

| 操作 | PW-SH5 |
| --- | --- |
| ページを戻す／進める | **Z／X**。0〜6 |
| ペン | 中央の見開きと下段に直接タッチ |
| 十字キー | 矢印キー |
| ピコの赤ボタン | **決定** |
| カートリッジのリセット | **Backspace** |
| 内蔵スピーカー | **音声**でオン／オフ。起動時はオフ |

診断カートリッジでは、ページをめくると見開きと上段の色が変わります。見開きと下段に触れるとペン位置が表示され、上段がそれぞれ異なる色になります。音声をオンにして **決定** を押すと確認音が鳴ります。

ゲーム映像は上段だけ、ペンやページ操作は変わった範囲だけをLCDへ転送します。ゲーム映像1フレームの転送量は **819,840 → 240,000バイト**で、約71%減りました。実機の表示速度は未計測です。画面表示に問題が出る場合は、カードの `uEnv.txt` を `fullframes=1` に変更して再起動できます。[起動処理と表示の詳細](docs/boot.md)

## 手持ちのカートリッジを使う

利用できる非圧縮のピコ用ROM（`.pco`／`.bin`、最大4 MiB）をパックし、SDカードのFAT32パーティション直下に `STORY.BIN` を置きます。市販のROMと絵本画像は別途用意してください。

```sh
python3 tools/pack.py my-cart.pco STORY.BIN
```

絵本画像を添えるときは、ページごとに左右を1枚にまとめた画像を指定します。画像を省略したページには白紙の見開きが表示されます。

```sh
python3 tools/pack.py my-cart.pco STORY.BIN --page 0=cover.png --page 1=spread01.jpg
```

`--page` にはPillowが必要です。画像は縦横比を保って452×250の枠に収めます。タッチ位置は `--touch X_MIN X_MAX Y_MIN Y_MAX` で調整できます。値はLRADCの生値で、標準は両軸とも0〜4095です。

## ビルドと検証

BrainLILOとU-Bootで起動し、PicoDriveをARM926EJ-S上でベアメタル実行します。Linuxでは、Arm GNU Toolchainとnewlib、ホスト用のC/C++コンパイラ、Git、Python 3を使います。

```sh
sudo apt install build-essential git gcc-arm-none-eabi binutils-arm-none-eabi \
  libnewlib-arm-none-eabi libnewlib-dev python3-venv
make deps
make -j
make check
```

ARM926試験はUnicorn 2を使用し、実際にリンクしたファームウェアで診断カートリッジを動かします。

```sh
python3 -m venv .deps/venv
. .deps/venv/bin/activate
python -m pip install unicorn==2.1.4
make emulate
```

SDイメージを生成するには `dosfstools`、`mtools`、binar-yのPW-SH5向け `vendor/boot.zip` が必要です。出力先は `build/Picobrain-SD.img` です。生成時にFAT32の内容を読み戻して照合します。[binar-yの起動部品と生成手順](https://github.com/Bongorian/binar-y/blob/main/docs/boot-sources.md)

```sh
sudo apt install dosfstools mtools
make sd BRAIN_BOOT=/path/to/binar-y/vendor/boot.zip
```

- `CROSS_COMPILE` でツールチェーンの接頭辞を指定できます。分離インストールしたnewlibは `NEWLIB_INCLUDE` と `NEWLIB_LIB` で指定できます。
- `make emulate` はブートZIPがあれば収録DTBを使い、単独のチェックアウトでは試験用DTBを生成します。GitHub Actionsではクロスビルド、ホスト試験、ARM926試験を実行します。
- ARM926試験で、起動と診断ROMへの復帰、部分・全画面転送、ページ送り、両面のペン入力、PSG・ADPCMの発音データを確認します。実機での起動、純正メニューのアイコン表示、LCD・ペン精度、内蔵スピーカー、市販タイトルの互換性は未確認です。

## ライセンス

PicoDriveと同じ非商用の条件で配布します。SDイメージには、ポートとPicoDriveの対応ソース `PICO-SRC.ZIP`、起動部品のソース `SOURCES.ZIP` が含まれます。[ライセンス](LICENSE) · [出典とクレジット](NOTICE)
