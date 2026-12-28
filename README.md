# Picobrain

<img src="assets/logo.png" width="320" alt="Picobrain">

**SHARP Brain PW-SH5で遊べるセガ・ピコのエミュレーターです。**

キーボードを左、画面を右にして縦に持ちます。上段にゲーム画面、中央に絵本の見開き、下段に青いペン用PADが並びます。絵本が付いていないときは中央に **NO BOOK** と表示します。中央と下段のどちらにも直接タッチできます。

[ダウンロード](https://github.com/Bongorian/Picobrain/releases) · [インストール](#インストール) · [操作](#操作) · [ROMと絵本の追加](#romと絵本の追加)

<img src="docs/boot.png" width="226" alt="黄色の起動画面に表示されるPicobrainロゴ"> <img src="docs/preview.png" width="226" alt="上からPico Spectrumの映像、絵本、青いペン用PAD">

## インストール

**対応機種はSHARP Brain PW-SH5です。** 配布ファイルは [Releases](https://github.com/Bongorian/Picobrain/releases) にあります。

| ファイル | 用途 |
| --- | --- |
| `Picobrain-SD.zip` | 新規インストール用。展開した `Picobrain-SD.img` を消去してよいmicroSDカード全体に書き込みます。既存データは消去されます。設定とステート用の専用領域が作られます。 |
| `Picobrain-update.zip` | FAT32で使っているカードへの追加・更新用。展開した中身をカードのルートへコピーします。同じ名前のPicobrainファイルは更新されます。保存には、カード上にPicobrain専用の保存領域が必要です。 |

SDイメージのFAT32領域は64 MiBです。既存カードの容量を使う場合は追加・更新用ZIPを使ってください。

配布ZIPは `SHA256SUMS` で照合できます。SDイメージを展開した後は、同梱の `Picobrain-SD.img.sha256` でも照合できます。

追加・更新版が使う場所は `アプリ/Picobrain/`、`PICO5X/`、`PBC5.txt`、`ROMS/PICO/` です。RetroBrainなどと同じカードに置けます。更新前に `PBC5.txt` の `fastmem` や `fullframes` を変更していた場合は、更新後のファイルにその値を反映してください。

### 起動する

1. SDカードを挿し、純正メニューで **ホーム → アクセサリー → 追加コンテンツ → 追加アプリ・動画 → カード → Picobrain** を選びます。
2. **ROM LIBRARY** が開きます。作品名をペンでタップするか、上下キーで選んで **決定** を押します。
3. 純正環境に戻るときは本体背面の **RESET** を押します。

### 付属デモ

| 作品 | 内容 |
| --- | --- |
| **Pico Spectrum** | 3種類の映像。ペンで中心を動かし、**決定**またはページ送りで演出を切り替えられます。 |
| **Pico Signal Relay** | 5つの映像パートと40秒のオリジナル曲を収録。**音声**で出力をオンにし、**決定**で曲と演出を先頭から再生します。 |

配布物に入っているROMはこの2本です。それぞれに絵本が付属します。[デモのソースとビルド手順](demos/BUILD.md)

## 操作

| 操作 | 初期割り当て |
| --- | --- |
| ポーズメニューを開く | **戻る** |
| 十字キー | 矢印キー。初期割り当てでは縦持ち・横持ちそれぞれの画面の向きに合わせます。 |
| ピコの赤ボタン | **決定** |
| 前／次のページ | **Z／X** |
| ページ0〜6へ直接移動 | 上段7キー。左から **Brain English／国語漢字／英和・和英／My辞書／履歴／ツール／一覧から選ぶ** |
| ペン | 中央の絵本または下段のPADに直接タッチ |
| カートリッジをリセット | **Backspace** |
| 音声出力を切り替え | **音声**。起動時はオフ |
| プレイ中に音量を調整 | 本体の **音量−／＋**。スピーカーは0〜18、ヘッドホンは0〜24 |
| 横画面に切り替え／戻す | **ホーム** |
| スクリーンショットを撮る | **M**。プレイ中にMを別の操作へ割り当てている場合は **Shift＋M** |

縦画面では、絵本があるときは見開きの下にページ番号を表示します。音声キーや音量キーを押すと、縦画面・横画面ともに操作結果が黄色い余白に約1.5秒表示されます。

スクリーンショットは、表示中の向きのままSDの `PICO5X/SHOTS/SHOT0001.BMP` から連番で保存します。メニューも **M** で撮影できます。保存中はプレイが一時停止し、完了すると **SHOT SAVED** が表示されます。

横画面ではゲーム映像だけを縦横2倍で中央に表示し、余白は黄色にします。映像内へのタッチはPADとして扱い、ポーズメニューは縦向きで表示します。縦画面では、絵本とPADがピコの別々の座標範囲に対応します。

以前のキー設定で **PAGE UP** に割り当てていた操作は、音量＋を専用キーにしたため **記号** キーで使えます。

メニューでは上下キーと **決定**、またはペンで項目を選びます。**戻る** で前の画面へ戻り、ポーズ画面からプレイを再開できます。

| メニュー | 操作 |
| --- | --- |
| **ROM LIBRARY** | 左右キーで一覧を送ります。11件以上では右端のバーをペンでドラッグできます。 |
| **DISPLAY** | **GAME SCALE** で4:3表示、原寸表示、ズームを選びます。**LCD REFRESH** で更新方式を選びます。**PEN CHECK** と **DEBUG INFO** もここで切り替えます。 |
| **KEY MAPPING** | 操作を選んで割り当てたいキーを押します。使用中のキーを指定した場合は割り当てが入れ替わります。**RESTORE DEFAULTS** で初期値に戻せます。 |
| **SAVE STATE / LOAD STATE** | 3つの共有スロットに保存時のゲーム画面と絵本のページ番号が表示されます。読み込む前に保存時と同じROMを開いてください。以前のステートは **NO PREVIEW** と表示され、保存し直すとサムネイルが付きます。 |
| **RESET** | **RESET CARTRIDGE** を選ぶと、現在のカートリッジを最初からやり直します。 |
| **CALIBRATE PEN** | 3つの十字を順にタップしてペン座標を補正します。 |
| **AUDIO** | **OUTPUT** でスピーカー／ヘッドホンを選びます。**VOLUME** は左右キーで調整し、**TEST TONE** で出力を確認できます。 |

**PEN CHECK** をオンにして縦画面に戻ると、ペンで触れた面が緑（絵本）かオレンジ（PAD）で示されます。下端に **BOOK** または **PAD** と、カートリッジに渡すピコのX・Y座標（10進数）が表示されます。

**DEBUG INFO** をオンにすると、ゲーム画面横の黄色い余白に **E**（エミュレーション）と **L**（ゲーム映像のLCD転送）の毎秒フレーム数が小さく表示されます。縦画面・横画面の両方で、約1秒ごとに更新します。両オプションの初期値はオフです。

保存領域があるカードでは、表示、キー割り当て、ペン補正、音声の設定とステートが電源を切った後も残ります。プレイ中に変えた音量は、ポーズメニューを開くか、**音声**で出力を切ったときに保存します。設定欄に **APPLIED FOR THIS SESSION** と出た場合は、その起動中だけ反映されています。

## ROMと絵本の追加

非圧縮のピコ用ROM（`.BIN` または `.PCO`、最大4 MiB）を、SDカードの `ROMS/PICO/` にコピーします。絵本を使うときは、同名の `.PBK` を同じフォルダーに置きます。ROMを選ぶと、対応する絵本が表示されます。

```text
ROMS/
└── PICO/
    ├── My Cartridge.BIN
    └── My Cartridge.PBK
```

左右のページを1枚の画像にまとめ、Pillowを入れたPythonで次のコマンドを実行します。ページ番号は0〜6です。指定のないページは白紙になります。

```sh
python3 tools/pack.py --book "My Cartridge.PBK" --page 0=cover.png --page 1=spread01.jpg
```

一覧は最大256件です。長い英数字の名前は先頭から表示し、日本語などの名前にはFATの短縮名を使います。旧カードでは `ROMS/PICO/` がない場合に `ROMS/` 直下を読みます。従来の絵本付きPCO1パックも扱えます。同名の `.PBK` を置くと、その絵本が優先されます。[SDカードに入っている追加ガイド](docs/ROM-ADD.TXT)

## 動作確認

PW-SH5実機で、ROMの起動、絵本との同時表示とページ送り、ペンの追従、内蔵スピーカーの確認音、設定とステートの保持を確認しました。Pico Signal Relayの映像と曲の同時再生はARM926モデルで通し確認済みです。実機での同デモの再生確認と、市販タイトルごとの互換性確認は今後の作業です。[起動と計測の詳細](docs/boot.md)

v0.6.9以降の配布設定は `fastmem=1` で、RAMキャッシュが有効です。起動画面で止まる場合は、SDのルートにある `PBC5.txt` で `fastmem=0` に変更して再起動してください。ゲーム中に描画が乱れる場合は、同じファイルで `fullframes=1` を試してください。[画面転送とRAMキャッシュ](docs/boot.md)

## 元にした実装

- **PicoDrive** をセガ・ピコのエミュレーションに使用しています。[PicoDrive](https://github.com/notaz/picodrive) · [使用したリビジョン](https://github.com/notaz/picodrive/commit/91a378c503e3ae7fa1966b19b55b18f234b98f60)
- **binar-y** のPW-SH5向け音声、SD、タッチパネル、キー入力を参照し、同プロジェクトの起動部品を使用しています。[binar-y](https://github.com/Bongorian/binar-y) · [起動部品の出典](https://github.com/Bongorian/binar-y/blob/main/docs/boot-sources.md)
- Brain Hackersの **BrainLILO** と **U-Boot Brain** を経由して、PW-SH5上でPicobrainを起動します。[BrainLILO](https://github.com/brain-hackers/brainlilo) · [U-Boot Brain](https://github.com/brain-hackers/u-boot-brain)
- 付属デモは **SGDK** で作成しました。[SGDK](https://github.com/Stephane-D/SGDK)

## ビルドと検証

LinuxでArm GNU Toolchain、newlib、ホスト用のC/C++コンパイラ、Git、Python 3を使います。

```sh
sudo apt install build-essential git patch gcc-arm-none-eabi binutils-arm-none-eabi \
  libnewlib-arm-none-eabi libnewlib-dev python3-venv
make deps
make -j NEWLIB_INCLUDE=/usr/include/newlib NEWLIB_LIB=/usr/lib/arm-none-eabi/newlib
make check
```

ARM926試験に使う診断カートリッジはテスト時に生成します。

```sh
python3 -m venv .deps/venv
. .deps/venv/bin/activate
python -m pip install unicorn==2.1.4
make emulate NEWLIB_INCLUDE=/usr/include/newlib NEWLIB_LIB=/usr/lib/arm-none-eabi/newlib
```

SDイメージと追加・更新用ZIPの生成には、`dosfstools`、`mtools`、binar-yの起動ZIPが必要です。生成したSDイメージはFAT32上のファイルを読み戻して照合します。[起動ZIPの入手・生成手順](https://github.com/Bongorian/binar-y/blob/main/docs/boot-sources.md)

```sh
sudo apt install dosfstools mtools
make sd BRAIN_BOOT=/path/to/binar-y/vendor/boot.zip \
  NEWLIB_INCLUDE=/usr/include/newlib NEWLIB_LIB=/usr/lib/arm-none-eabi/newlib
```

出力は `build/Picobrain-SD.img` と `build/Picobrain-update.zip` です。ツールチェーンの接頭辞は `CROSS_COMPILE`、分離インストールしたnewlibの場所は `NEWLIB_INCLUDE` と `NEWLIB_LIB` で指定できます。

## ライセンス

Picobrain本体はPicoDriveと同じ非商用条件で配布します。起動部品とSGDKにはそれぞれのライセンスが適用されます。配布物の `PICO5X/` には本体の対応ソース `PICO-SRC.ZIP`、起動部品のソース `boot-sources.zip`、ライセンスとクレジットを含めています。[本体のライセンス](LICENSE) · [出典とクレジット](NOTICE)
