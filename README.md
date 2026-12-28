# Picobrain

<p align="center"><img src="assets/logo.png" width="320" alt="Picobrain"></p>

**SHARP Brain PW-SH5向けのセガ・ピコ エミュレーターです。**

画面を縦に持つと、上からゲーム映像、絵本の見開き、ペン用PADが並びます。絵本とPADの両方にペンで触れられます。付属のデモ2本で、映像・ページ送り・ペン入力を試せます。

[ダウンロード](https://github.com/Bongorian/Picobrain/releases) · [導入と更新](docs/install.md) · [操作ガイド](docs/controls.md) · [English quick start](docs/english.md)

<p align="center">
  <img src="docs/preview.png" width="225" alt="縦画面の上段にPico Signal Relayの映像、中央に絵本、下段に青いPAD">
  <img src="docs/menu-state.png" width="225" alt="サムネイルとページ番号が並ぶセーブステート画面">
</p>

## はじめる

必要なのは **PW-SH5本体**、**microSDカード**、カードに書き込めるPCです。

| 使い方 | ダウンロードするもの |
| --- | --- |
| 空のカードに入れる | **Picobrain-SD.zip**。展開したイメージをカード全体に書き込みます。カードの内容は消去されます。 |
| 既存のFAT32カードに追加する・更新する | **Picobrain-update.zip**。展開した中身をカードのルートへコピーします。 |

インストール後、本体メニューの **追加アプリ・動画 → カード → Picobrain** で起動します。**ROM LIBRARY** から **Pico Spectrum** を選び、ペンで演出の中心を動かしたり、**X** で絵本をめくったりできます。具体的な書き込み手順と、設定・ステートの保存条件は[導入ガイド](docs/install.md)にまとめています。

## できること

- 縦画面では絵本とPADを別々に操作できます。**ホーム** で、ゲーム映像を2倍で中央に表示するキー操作専用の横画面へ切り替えられます。
- カードに保存領域があれば、ゲーム画面付きのステートを3スロットに保存できます。**M** で画面をBMPにも保存できます。
- 自分のROMと絵本は `ROMS/PICO/` に追加できます。付属デモにはそれぞれ絵本が付いています。[ROMと絵本の追加](docs/cartridges.md) · [付属デモのビルド](demos/BUILD.md)

## 対応範囲

対象は **SHARP Brain PW-SH5** です。PW-SH5実機では過去の版で起動、ペン入力、絵本のページ送り、内蔵スピーカーの確認音、保存の保持を検証しました。最新配布ビルドのスクリーンショットはARM926モデルとPCで検証しています。確認した版・環境と未確認項目は[検証記録](docs/testing.md)を参照してください。

## 資料とクレジット

[ビルドとテスト](docs/build.md) · [起動・描画・保存のしくみ](docs/boot.md) · [性能計測の記録](docs/performance.md) · [画面デザイン](docs/artwork.md) · [不具合報告](.github/ISSUE_TEMPLATE/bug_report.md)

エミュレーションには **PicoDrive** を使い、PW-SH5向けの音声・SD・タッチ・キー入力では **binar-y** を参照しています。起動部品は **BrainLILO**、**exeopener**、**U-Boot Brain**、付属デモのビルドには **SGDK** を使用しています。[PicoDrive](https://github.com/notaz/picodrive/tree/91a378c503e3ae7fa1966b19b55b18f234b98f60) · [binar-y](https://github.com/Bongorian/binar-y) · [BrainLILO](https://github.com/brain-hackers/brainlilo) · [U-Boot Brain](https://github.com/brain-hackers/u-boot-brain) · [SGDK](https://github.com/Stephane-D/SGDK)

Picobrain本体はPicoDriveと同じ非商用条件で配布します。起動部品とSGDKにはそれぞれのライセンスが適用されます。[ライセンス](LICENSE) · [出典、対応ソース、著作権表示](NOTICE)
