#!/bin/sh
# On AArch64 Linux: ./build.sh /path/to/new/sdlpal_libretro.so
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
out=${1:?Specify a new output file}
if [ -e "$out" ]; then
    echo "Output already exists: $out" >&2
    exit 1
fi
case "$(uname -sm)" in
    'Linux aarch64') ;;
    *) echo "Build with the recorded AArch64 Linux compiler environment." >&2; exit 1 ;;
esac
(cd "$here" && sha256sum -c SHA256SUMS)
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
mkdir "$stage/sdlpal"
tar -xzf "$here/sdlpal-f485553.tar.gz" --strip-components=1 -C "$stage/sdlpal"
tar -xzf "$here/SDL-1.2-5e4a697.tar.gz" --strip-components=1 -C "$stage/sdlpal/3rd/SDL"
patch -s -d "$stage/sdlpal" -p1 < "$here/video-startup.patch"
cmake -S "$stage/sdlpal/libretro" -B "$stage/build" -DCMAKE_BUILD_TYPE=Release "-DCMAKE_C_FLAGS=-include stddef.h"
cmake --build "$stage/build" --parallel "${JOBS:-2}"
cp "$stage/build/sdlpal_libretro.so" "$out"
sha256sum "$out"
