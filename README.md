<div align="center">

<img src="assets/logo.png" width="420" alt="Picobrain">

# Picobrain

**SHARP Brain PW-SH5で遊べる、セガ・ピコ エミュレーター。**

電子辞書を縦に持つと、上からゲーム画面、絵本の見開き、青いペン用PADが並びます。<br>
絵本をめくり、ペンで触って、付属の2本のデモを遊べます。

[![Download](https://img.shields.io/badge/Download-GitHub_Releases-FFCC00?labelColor=202565)](https://github.com/Bongorian/Picobrain/releases)
[![Target: SHARP Brain PW-SH5](https://img.shields.io/badge/Target-PW--SH5-009E4F?labelColor=202565)](docs/testing.md)
[![Build and test](https://github.com/Bongorian/Picobrain/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/Bongorian/Picobrain/actions/workflows/ci.yml)
[![License: Non-commercial](https://img.shields.io/badge/License-Non--commercial-FA8900?labelColor=202565)](LICENSE)

[🚀 はじめる](#quick-start) · [🎮 付属デモ](#demos) · [🕹️ 操作ガイド](docs/controls.md) · [📚 資料](#documentation) · [English quick start](docs/english.md)

</div>

---

<a name="demos"></a>

## 🎮 付属デモで遊ぶ

| **Pico Signal Relay** | **Pico Spectrum** |
| :---: | :---: |
| <a href="docs/preview.png"><img src="docs/preview.png" width="260" alt="Pico Signal RelayのAcquisition。海面を思わせる映像、同じ場面の絵本、青いPAD"></a> | <a href="docs/pico-spectrum.png"><img src="docs/pico-spectrum.png" width="260" alt="Pico SpectrumのOrbit Garden。球が軌道を描く映像、ペン操作を案内する絵本、青いPAD"></a> |
| 40秒のオリジナル曲に合わせて、5つの映像が展開します。**音声** をオンにし、**決定** で最初から再生できます。 | ペンで軌道の中心を動かし、**X** で絵本と演出を切り替えます。 |
| [Pico Signal Relayの遊び方とソース](demos/pico-signal-relay/README.md) | [Pico Spectrumの遊び方とソース](demos/pico-spectrum/README.md) |

画像を選ぶと、ARM926モデルで撮影した480 × 854の画面を開けます。

<a name="quick-start"></a>

## 🚀 はじめる

**PW-SH5本体**、**microSDカード**、カードに書き込めるPCを用意します。

| カード | 配布ファイル | 書き込み方 |
| --- | --- | --- |
| 空のカード・初期化してよいカード | **Picobrain-SD.zip** | 展開したイメージをカード全体へ書き込みます。**既存の内容は消去されます。** |
| 既存のFAT32カードに追加・更新 | **Picobrain-update.zip** | 展開したファイルをカードのルートへコピーします。設定・ステートの保存には専用の保存領域が必要です。 |

1. 配布ZIPを入手し、導入手順に沿ってmicroSDに書き込みます。 [ダウンロード](https://github.com/Bongorian/Picobrain/releases) · [導入と更新](docs/install.md)
2. PW-SH5の **ホーム → アクセサリー → 追加コンテンツ → 追加アプリ・動画 → カード → Picobrain** を開きます。
3. **ROM LIBRARY** でデモを選び、画面を右にして縦に持ちます。**Z / X** で絵本をめくり、中央の絵本や下段のPADをペンでなぞってみてください。

## 🕹️ 手元のキーでできること

| 操作 | できること |
| --- | --- |
| **ホーム** | 縦画面と、ゲーム映像を2倍で中央に置く横画面を切り替えます。横画面のゲーム操作には本体キーを使います。 |
| **戻る** | ポーズメニューを開きます。ROM選択、キー設定、リセット、ステートの保存・復元ができます。 |
| **音声** / **音量 −・＋** | プレイ中に音声と音量を切り替えます。**AUDIO → TEST TONE** で出力を確認できます。 |
| **M** | `PICO5X/SHOTS/` にスクリーンショットをBMPで保存します。 |

| ポーズメニュー | サムネイル付きステート |
| :---: | :---: |
| <a href="docs/menu.png"><img src="docs/menu.png" width="200" alt="Picobrainのポーズメニュー。ROMライブラリ、表示、キー設定、保存の項目が並ぶ"></a> | <a href="docs/menu-state.png"><img src="docs/menu-state.png" width="200" alt="ゲーム映像のサムネイルと絵本のページ番号が並ぶ、3枠のセーブステート画面"></a> |

[操作ガイド](docs/controls.md) · [画面デザイン](docs/artwork.md)

## 📚 自分のROMと絵本を追加する

ROMを `ROMS/PICO/` に置くと、ライブラリから開けます。絵本を付ける場合は、同じフォルダーに `My Game.BIN` と `My Game.PBK` のように拡張子以外をそろえて置きます。 [対応形式と絵本の作り方](docs/cartridges.md)

<a name="documentation"></a>

## 🧰 資料と対応範囲

対象は **SHARP Brain PW-SH5** です。過去のビルドでは実機で起動、絵本のページ送り、ペン入力、音声の確認音、保存の保持を確認しました。1.0候補の横画面の変更はARM926モデルで検証済みです。 [実機とモデルでの検証記録](docs/testing.md) · [性能計測](docs/performance.md)

| 知りたいこと | 資料 |
| --- | --- |
| 導入・操作 | [SDカードへの導入と更新](docs/install.md) · [操作ガイド](docs/controls.md) · [English quick start](docs/english.md) |
| 開発 | [ビルドとテスト](docs/build.md) · [起動・描画・保存のしくみ](docs/boot.md) · [デモROMのビルド](demos/BUILD.md) |
| 報告 | [不具合報告の書き方](.github/ISSUE_TEMPLATE/bug_report.md) |

## 🤝 クレジット

エミュレーションには **PicoDrive** を使用し、PW-SH5の音声・SD・タッチ・キー入力では **binar-y** を参照しています。起動には **BrainLILO**、**exeopener**、**U-Boot Brain** を使用し、付属デモは **SGDK** で制作しています。 [PicoDrive](https://github.com/notaz/picodrive/tree/91a378c503e3ae7fa1966b19b55b18f234b98f60) · [binar-y](https://github.com/Bongorian/binar-y) · [BrainLILO](https://github.com/brain-hackers/brainlilo) · [U-Boot Brain](https://github.com/brain-hackers/u-boot-brain) · [SGDK](https://github.com/Stephane-D/SGDK)

Picobrain本体はPicoDriveと同じ非商用条件で配布します。起動部品とSGDKにはそれぞれのライセンスが適用されます。 [ライセンス](LICENSE) · [出典、対応ソース、著作権表示](NOTICE)
