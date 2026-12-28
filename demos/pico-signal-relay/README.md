# Pico Signal Relay

40秒のサウンドトラックと5つの映像パートを収録した、セガ・ピコ用のメガデモです。曲はオリジナルのインストゥルメンタルをモノラル10 kHzのuPD7759用ADPCMに変換し、ピコのFIFOへ転送します。音量メーターは同じ曲の帯域別データから表示します。

Picobrainでは `ROMS/PICO/` に `Pico Signal Relay.BIN` を入れ、ライブラリから選びます。**音声** キーでスピーカーをオンにできます。ペンで演出の中心を動かせます。ページ送りで演出を選び、**決定** で自動進行と曲を最初から再開します。

## ビルド

ビルド済みのSGDK、対応する68000ツールチェーン、JDK、Python 3、およびNumPyとSciPyが必要です。曲を差し替える場合は40秒のPCM16 WAVを用意してください。ファームウェアのルートで `make deps` を実行し、参照用のPicoDriveを取得します。

```sh
make -C demos/pico-signal-relay GDK=/path/to/SGDK WAV=/path/to/music.wav
```

出力は `out/rom.bin` です。ADPCMのエンコーダーは、同じPicoDriveにあるデコーダーのステップ表を入力として読みます。

付属の `assets/score.wav` はこのデモ用に制作した曲のマスターです。`WAV` の指定を省くとこのファイルを使用します。

```sh
python3 demos/pico-signal-relay/tools/book.py "Pico Signal Relay.PBK"
```

絵本にはPython 3、Pillow、DejaVu Sansを使います。[SGDK](https://github.com/Stephane-D/SGDK) · [SGDKのライセンス](../SGDK-LICENSE.txt)

[配布ROMのビルド環境](../BUILD.md)
