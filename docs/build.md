# ビルドとテスト

[← Picobrain](../README.md) · [技術資料](boot.md) · [検証記録](testing.md)

Ubuntu 24.04のCIで、Arm GNU Toolchain、newlib、ホストのC/C++コンパイラとPython 3を使用しています。

## ファームウェア

```sh
sudo apt install build-essential git patch gcc-arm-none-eabi binutils-arm-none-eabi \
  libnewlib-arm-none-eabi libnewlib-dev python3-venv
make deps
make -j NEWLIB_INCLUDE=/usr/include/newlib NEWLIB_LIB=/usr/lib/arm-none-eabi/newlib
make check
```

ファームウェアは `build/brain.zImage` に出力されます。配布ソースZIPには固定したPicoDriveのソースが含まれ、同じ場所へ展開すると `make deps` での取得を省けます。別のツールチェーンは `CROSS_COMPILE`、newlibの配置は `NEWLIB_INCLUDE` と `NEWLIB_LIB` で指定できます。

## ARM926の動作試験

```sh
python3 -m venv .deps/venv
. .deps/venv/bin/activate
python -m pip install unicorn==2.1.4
make emulate NEWLIB_INCLUDE=/usr/include/newlib NEWLIB_LIB=/usr/lib/arm-none-eabi/newlib
```

試験用カートリッジはビルド時に生成します。ARM926モデルで起動、画面転送、ペン、PSG・ADPCM、ROM選択、ステート、スクリーンショットを試験します。

## SDイメージと更新用ZIP

Linuxの `dosfstools`、`mtools` と、binar-yの起動用 `boot.zip` が必要です。Picobrainのルートで次を実行すると、固定した版のbinar-yから準備できます。起動部品を初めて作るときはインターネット接続が必要です。[起動部品の出典](https://github.com/Bongorian/binar-y/blob/e4b7bac8710a6005b192d0810872301b653724ae/docs/boot-sources.md) · [クレジット](../NOTICE)

```sh
sudo apt install dosfstools mtools curl ca-certificates python3-dev python3-setuptools \
  bison flex libssl-dev libgnutls28-dev swig device-tree-compiler bc python3-pyelftools
git clone https://github.com/Bongorian/binar-y.git ../binar-y
git -C ../binar-y checkout --detach e4b7bac8710a6005b192d0810872301b653724ae
make -C ../binar-y vendor/boot.zip
make sd BRAIN_BOOT=../binar-y/vendor/boot.zip \
  NEWLIB_INCLUDE=/usr/include/newlib NEWLIB_LIB=/usr/lib/arm-none-eabi/newlib
```

`build/Picobrain-SD.img`、同イメージのSHA-256、`build/Picobrain-update.zip` が生成されます。イメージ中のFAT32ファイルを読み戻してから、配布用の出力を確定します。[付属デモのビルド](../demos/BUILD.md)
