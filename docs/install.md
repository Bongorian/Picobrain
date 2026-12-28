# 導入と更新

[← Picobrain](../README.md) · [操作ガイド](controls.md) · [English](english.md)

対象機種は **SHARP Brain PW-SH5** です。PCで読み書きできるmicroSDカードを用意し、[Releases](https://github.com/Bongorian/Picobrain/releases) から用途に合うZIPを入手します。

| 手元のカード | 配布ファイル | 設定・ステートの保存 |
| --- | --- | --- |
| 初めて使う、または初期化してよい | `Picobrain-SD.zip` | 専用の保存領域が作られます。 |
| 既存のFAT32カードに追加したい | `Picobrain-update.zip` | 専用の保存領域がある場合に使えます。 |
| Picobrainを導入済みで更新したい | `Picobrain-update.zip` | 保存領域を保持したまま更新できます。 |

## 空のカードに入れる

1. SDカードの必要なデータをPCに退避します。**この手順はカード全体の内容を消去します。**
2. `Picobrain-SD.zip` を展開し、ディスクイメージ書き込みツールで `Picobrain-SD.img` を**カード全体**へ書き込みます。Raspberry Pi Imagerを使う場合は、OSの **Use custom** から `Picobrain-SD.img` を選び、書き込み先の容量を確認して進みます。[Imagerで手持ちのイメージを書き込む](https://www.raspberrypi.com/documentation/computers/imager.html)
3. 書き込みが完了したら、安全に取り外して本体へ戻します。

イメージには64 MiBのFAT32領域と1 MiBの保存領域が入っています。PCが保存領域のフォーマットを要求した場合はキャンセルしてください。カードの容量を生かしたい場合は、既存のFAT32カードへ追加する方法を使えます。

## 既存のカードに追加・更新する

1. PCでカードのFAT32領域を開きます。既存の `PBC5.txt` を調整している場合は、更新前にコピーを取ります。
2. `Picobrain-update.zip` の中身をカードの**ルート**へコピーします。フォルダーはまとめて置き換えず、同じ場所にあるものと結合します。
3. 別の値を使っていた場合は、コピー後の `PBC5.txt` に `fastmem` と `fullframes` の値を反映します。安全に取り外して本体へ戻します。

使う場所は `アプリ/Picobrain/`、`PICO5X/`、`PBC5.txt`、`ROMS/PICO/` です。同名の付属デモとPicobrainのファイルは更新されます。RetroBrainなどと同じカードに置けます。設定・ステートの専用領域がない場合も、FAT32にスクリーンショットを保存できます。

## 初回起動

1. 本体の **ホーム → アクセサリー → 追加コンテンツ → 追加アプリ・動画 → カード → Picobrain** を開きます。
2. **ROM LIBRARY** で **Pico Spectrum** をペンでタップするか、上下キーで選んで **決定** を押します。
3. 画面を右にして縦に持ち、ペンでPADをなぞります。**X** で絵本の次のページを開けます。
4. 純正画面に戻るときは本体背面の **RESET** を使います。

## 困ったとき

| 症状 | 確認すること |
| --- | --- |
| 追加アプリに出ない | カード直下に `アプリ/Picobrain/AppMain.exe` があるか確認します。 |
| 起動画面で止まる | 背面の **RESET** で戻り、SD直下の `PBC5.txt` で `fastmem=0` に変更して再起動します。 |
| ゲーム中に表示が乱れる | **DISPLAY → LCD REFRESH → FULL** を試します。起動時から適用する場合は `PBC5.txt` の `fullframes=1` を使います。 |
| 音が聞こえない | **戻る → AUDIO → TEST TONE** で、選択した出力先と音量を確認します。 |
| 設定が電源オフ後に残らない | **APPLIED FOR THIS SESSION** が出ていれば、専用保存領域を使えていません。 |

新規導入用ZIPと更新用ZIPはリリースの `SHA256SUMS` で、展開したSDイメージは同梱の `Picobrain-SD.img.sha256` で照合できます。[検証記録](testing.md) · [不具合報告](../.github/ISSUE_TEMPLATE/bug_report.md)

たとえばWindowsのPowerShellでは `Get-FileHash .\Picobrain-update.zip` を実行し、表示の `Hash` を `SHA256SUMS` の該当行と比較します。
