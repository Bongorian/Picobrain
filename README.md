# Picobrain

<img src="assets/logo.png" width="320" alt="紺地に黄・緑・赤・橙・白のPicobrainロゴ">

**SHARP Brain PW-SH5 で遊ぶ、セガ・ピコのベアメタルエミュレーター。**

キーボードを左、縦にしたディスプレイを右にして持ちます。上段はゲーム映像、中央は絵本の見開き、下段はタッチパネル。絵本と下段のどちらにもペンで直接触れられます。

[SDイメージを入手](https://github.com/Bongorian/Picobrain/releases) · [起動手順](#起動) · [手持ちのカートリッジを使う](#手持ちのカートリッジを使う) · [ビルド](#ビルドと検証)

<img src="docs/boot.png" width="226" alt="ロゴとカートリッジ確認を表示する起動画面"> <img src="docs/preview.png" width="226" alt="上段のゲーム画面、中央の見開き、下段のペン位置を表示する診断画面">

起動画面と、付属の診断カートリッジをARM926エミュレーションで動かした画像です。

## 起動

1. [Releases](https://github.com/Bongorian/Picobrain/releases) から `Picobrain-SD.zip` を入手します。展開した `Picobrain-SD.img` のSHA-256は、同梱の `Picobrain-SD.img.sha256` で照合できます。
2. イメージをディスクイメージ書き込みツールで、消去してよいmicroSDHCカードの**デバイス全体**に書き込みます。カードの既存データは消去されます。
3. カードを挿し、純正メニューで **ホーム → アクセサリー → 追加コンテンツ → 追加アプリ・動画 → カード → Picobrain** を選びます。
4. 起動後は **ROM LIBRARY** が開きます。作品名を選んで **決定** を押します。付属のデモは **Pico Diagnostic Demo** です。
5. 純正環境に戻るには、本体背面の **RESET** を押します。

既存のFAT32カードには、共存用の配布ZIPを展開できます。Picobrainは `アプリ/Picobrain/`、`PICO5X/`、`PBC5.txt`、`ROMS/PICO/` を使います。RetroBrainなどのアプリと同じカードに置けます。共存用ZIPはカードを初期化しません。

## 操作

| 操作 | PW-SH5 |
| --- | --- |
| ポーズメニュー | **戻る** |
| ページを戻す／進める | **Z／X**。0〜6 |
| ペン | 中央の見開きと下段に直接タッチ |
| 十字キー | 矢印キー |
| ピコの赤ボタン | **決定** |
| カートリッジのリセット | **Backspace** |
| 内蔵スピーカー | **音声**でオン／オフ。起動時はオフ |

メニューは **↑／↓** と **決定**、またはペンで操作します。**戻る** で前の画面へ戻り、最上段のメニューではゲームを再開します。

| メニュー | 操作 |
| --- | --- |
| **ROM LIBRARY** | SDの `ROMS/PICO/` からカートリッジを選択。右端のバーをペンでドラッグ、または左右キーで一覧を送る |
| **DISPLAY** | 上段の映像を **4 / 3**、中央に原寸表示する **1 / 1**、外周を少し切り取る **ZOOM** から選択。LCD更新は **AUTO**（通常は部分更新）または **FULL** |
| **KEY MAPPING** | 操作を選んで、割り当てたいキーを押す。すでに使われているキーは割り当てを交換。**RESTORE DEFAULTS** で初期値に戻す |
| **SAVE STATE / LOAD STATE** | 3つの共通スロットに途中経過を保存・読込。保存時と同じROMを開いてから読み込む |
| **RESET** | 確認画面からカートリッジを再起動 |
| **CALIBRATE PEN** | 3つの十字を順にタップしてペン座標を補正 |
| **AUDIO** | 内蔵スピーカー／ヘッドホンを選択し、**VOLUME** を左右キーで調整。**TEST TONE** で選んだ出力先に短い確認音を鳴らす |

メニューを開いている間はゲームが止まります。ステートにはゲームの途中経過と絵本のページ番号が含まれます。Picobrainの保存領域があるSDでは、表示設定、キー割り当て、ペン補正、音声の出力先と音量、ステートが電源を切った後もカードに残ります。

診断カートリッジでは、ページをめくると見開きと上段の色が変わります。見開きと下段に触れるとペン位置が表示され、上段がそれぞれ異なる色になります。音声をオンにすると **決定** を押している間、確認音が鳴ります。

VJ Machineのような無音のカートリッジでも、**戻る → AUDIO → TEST TONE** でスピーカーやヘッドホンを確認できます。テストはゲームを一時停止した状態で、現在の出力先と音量を使います。

通常は上段のゲーム映像と、変更があったUIの範囲をLCDへ転送します。ペンの表示や消去は帯が残らないよう全画面を一度に更新します。ゲーム映像1フレームの転送量は全画面更新の819,840バイトに対し、4:3では240,000バイト、320×224の原寸表示では143,360バイトです。実機の表示速度は未計測です。画面表示に問題が出る場合は、カードの `PBC5.txt` を `fullframes=1` に変更して再起動できます。[起動処理と表示の詳細](docs/boot.md)

30 fpsを目標に、CPUが使うRAMのキャッシュを試せるようにしました。カードの `PBC5.txt` で `fastmem=1` にすると有効になります。初期値は `fastmem=0` です。[RAMキャッシュと音声タイミング](docs/boot.md#v060のramキャッシュと音声タイミング)

## 手持ちのカートリッジを使う

非圧縮のピコ用ROM（`.BIN`／`.PCO`、最大4 MiB）は、SDカードの `ROMS/PICO/` に入れます。一覧には最大256件表示します。英数字を使った長いファイル名は先頭35文字まで表示し、日本語などの名前にはFATの短縮名を使います。旧カードは `ROMS/PICO/` がない場合に限り、直下の `ROMS/` を読みます。

絵本を追加するには、ROMと同じ名前で拡張子が `.PBK` のファイルを同じフォルダーに置きます。ROMを選ぶと、中央の見開きに絵本が表示され、ページ送りボタンで切り替わります。下の例では **Pico Spectrum.BIN** を選びます。

```text
ROMS/
└── PICO/
    ├── Pico Spectrum.BIN
    └── Pico Spectrum.PBK
```

絵本を作るときは、見開きごとに左右を1枚にまとめた画像を指定します。ページ番号は0〜6で、省略したページは白紙になります。

```sh
python3 tools/pack.py --book "Pico Spectrum.PBK" --page 0=cover.png --page 1=spread01.jpg
```

`--page` にはPillowが必要です。画像は縦横比を保って452×250の枠に収めます。従来のROMと絵本をまとめたPCO1パックも `ROMS/PICO/` に置けます。同名の `.PBK` がある場合はそちらのページを使います。パックに設定したタッチ範囲はそのまま適用します。SDカードでも `PICO5X/ROM-ADD.TXT` を確認できます。

## ビルドと検証

BrainLILOとU-Bootで起動し、PicoDriveをARM926EJ-S上でベアメタル実行します。Linuxでは、Arm GNU Toolchainとnewlib、ホスト用のC/C++コンパイラ、Git、Python 3を使います。

```sh
sudo apt install build-essential git patch gcc-arm-none-eabi binutils-arm-none-eabi \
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
- ARM926試験で、起動と診断ROMへの復帰、部分・全画面転送、ページ送り、両面のペン入力、PSG・ADPCMの発音データを確認します。SDHCのモデルを使って、メニューからのROM選択、表示設定、キー変更、リセット、ステートの保存と再起動後の復元も確認します。PW-SH5実機ではVJ Machineの起動、ステートの保存・復元、電源再投入後の設定とステートの保持を確認しました。LCD・ペン精度、内蔵スピーカー、市販タイトルの互換性は未確認です。[実機での計測結果](docs/boot.md#pw-sh5実機での計測)

## ライセンス

PicoDriveと同じ非商用の条件で配布します。SDイメージには、ポートとPicoDriveの対応ソース `PICO-SRC.ZIP`、起動部品のソース `SOURCES.ZIP` が含まれます。[ライセンス](LICENSE) · [出典とクレジット](NOTICE)
