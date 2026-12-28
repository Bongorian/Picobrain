#!/bin/sh
set -eu
destination=${1:-.deps/picodrive}
revision=91a378c503e3ae7fa1966b19b55b18f234b98f60
if [ -f "$destination/.pinned-revision" ] && [ "$(cat "$destination/.pinned-revision")" = "$revision" ]; then
    exit 0
fi
if [ ! -e "$destination/.git" ]; then
    mkdir -p "$(dirname "$destination")"
    git init "$destination"
    git -C "$destination" remote add origin https://github.com/notaz/picodrive.git
fi
if [ "$(git -C "$destination" rev-parse --verify HEAD 2>/dev/null || true)" != "$revision" ]; then
    git -C "$destination" fetch --depth=1 origin "$revision"
    git -C "$destination" checkout --detach "$revision"
fi
git -C "$destination" submodule update --init --depth 1 cpu/cyclone pico/sound/emu2413
