# Pico Spectrum

ペンで中心を動かし、**決定**またはページ送りで3つの映像を切り替える、セガ・ピコ向けのデモです。

リポジトリのルートからビルドします。SGDK 2.12、対応する68000ツールチェーン、JDKが必要です。絵本の生成にはPython 3、Pillow、DejaVu Sansを使います。

```sh
make -C demos/pico-spectrum GDK=/path/to/SGDK
python3 demos/pico-spectrum/tools/book.py "Pico Spectrum.PBK"
```

カートリッジの出力は `demos/pico-spectrum/out/rom.bin` です。`Pico Spectrum.BIN` に改名し、対応する `Pico Spectrum.PBK` と一緒にSDの `ROMS/PICO/` に置きます。[SGDK](https://github.com/Stephane-D/SGDK) · [SGDKのライセンス](../SGDK-LICENSE.txt)

[配布ROMのビルド環境](../BUILD.md)
