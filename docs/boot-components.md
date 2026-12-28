# Picobrainの起動部品と対応ソース

このファイルは、配布カードの `PICO5X/boot-sources.zip` に `README.md` として入っています。

| アーカイブ内のファイル | 内容 |
| --- | --- |
| `u-boot-brain.tar.gz` | U-Boot Brainのソース。binar-yで起動ロゴを外し、シリアル出力を選んだ版です。 |
| `pwsh5.config` / `pwsh4.config` | 元の起動用バンドルを生成する際に使ったビルド設定。Picobrainの配布ではPW-SH5の起動部品を使います。 |
| `dts/` | DTBの生成に使ったDTS、ヘッダー、ライセンス。 |
| `brainlilo.tar.gz` | BrainLILO 4.1.0の対応ソース。 |

起動用バンドルの生成手順と上流の版は、[binar-yの起動部品ガイド](https://github.com/Bongorian/binar-y/blob/e4b7bac8710a6005b192d0810872301b653624ae/docs/boot-sources.md)を参照してください。exeopenerの出典とライセンスは、配布カードにある `PICO5X/NOTICE.txt` と `PICO5X/licenses/opener.txt` に記載しています。

## PW-SH5のU-BootとDTBを生成する

対応ソースZIPの展開先で、Arm GNU Toolchain、Cプリプロセッサ、デバイスツリーコンパイラを使います。

```sh
tar xzf u-boot-brain.tar.gz
mkdir -p obj5
cp pwsh5.config obj5/.config
make -C u-boot-brain O="$PWD/obj5" CROSS_COMPILE=arm-none-eabi- -j4 u-boot.bin
cpp -nostdinc -Idts/include -undef -D__DTS__ -x assembler-with-cpp \
  dts/arch/arm/boot/dts/imx28-pwsh5.dts |
  dtc -I dts -O dtb -o imx28-pwsh5.dtb
```

BrainLILOのビルド方法は `brainlilo.tar.gz` 内のREADMEを参照してください。カードを組み立てるとき、Picobrainの [`tools/coexist.py`](https://github.com/Bongorian/Picobrain/blob/main/tools/coexist.py) が配布バイナリ内のパスとドライバー名を置き換えます。このスクリプトは `PICO5X/PICO-SRC.ZIP` に同梱しています。
