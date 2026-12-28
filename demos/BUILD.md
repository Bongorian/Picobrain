# 付属デモのビルド

両方のROMに [SGDKの d63c5bd](https://github.com/Stephane-D/SGDK/commit/d63c5bd24088bf4ef0cdb8ff371e0399ad6023fb) を使用しています。SGDKが案内している68000向けのツールチェーンで、各デモのREADMEにある `make` コマンドを実行できます。

配布ROMを作成したLinux環境では、GNU GCC 13.2の `m68k-linux-gnu-` ツールチェーンを使いました。この構成ではSGDKのLTO用バイトコードをそのままリンクできないため、コンパイラに `-fno-lto -fno-use-linker-plugin` を末尾で付けてライブラリの通常の機械語をリンクしました。68000用の整数除算は、このフォルダーにある `tools/m68k-division.c` を使いました。

リポジトリのルートで `GDK` に上のSGDKチェックアウトの絶対パスを設定してください。Javaと、Signal Relayの曲を変換するPython 3、NumPy、SciPyも必要です。

```sh
build_dir="$(mktemp -d)"
cat > "$build_dir/m68k-gcc" <<'SH'
#!/bin/sh
exec m68k-linux-gnu-gcc "$@" -fno-lto -fno-use-linker-plugin -Wl,--build-id=none
SH
chmod +x "$build_dir/m68k-gcc"
m68k-linux-gnu-gcc -m68000 -O2 -c demos/tools/m68k-division.c -o "$build_dir/division.o"
m68k-linux-gnu-ar rcs "$build_dir/libdivision.a" "$build_dir/division.o"
for demo in pico-spectrum pico-signal-relay; do
  make -C "demos/$demo" GDK="$GDK" PREFIX=m68k-linux-gnu- \
    CC="$build_dir/m68k-gcc" LIBGCC="$build_dir/libdivision.a -lgcc"
done
```

ソース配布物にはデモの曲と絵本の生成入力があります。絵本を再生成するには、各デモのREADMEにあるPythonコマンドを使ってください。
