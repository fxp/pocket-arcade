#!/bin/sh
# CC selects the target Linux compiler, or a native compiler for the host tests.
set -eu
cd "$(dirname "$0")"
: "${CC:?Set CC to the Linux C compiler}"
dest=${CORE_OUTPUT_DIR:-../rootfs_overlay/usr/local/lib}
jobs=${JOBS:-4}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$dest"

build_core() {
    folder=$1
    digest=$2
    library=$3
    shift 3
    archive="vendor/$folder/$digest.tar.gz"
    echo "$digest  $archive" | sha256sum --check --status
    mkdir "$work/$folder"
    tar -xzf "$archive" --strip-components=1 -C "$work/$folder"
    make -j"$jobs" -C "$work/$folder" -f Makefile.libretro platform=unix \
        CC="$CC -ffile-prefix-map=$work=/usr/src/pocket-arcade/cores" LDFLAGS="${LDFLAGS:+$LDFLAGS }-Wl,-s" "$@"
    install -m 0755 "$work/$folder/${library}_libretro.so" "$dest/${library}_libretro.so"
}

build_core snes9x2010 bf41252ffe1cada7d83134da78ce3ed35729da5d266bf9f891ab423992dd2c00 snes9x2010 \
    GIT_VERSION=-82904a9
# Cartridge-only setup. Use the bundled zlib headers also when building without CHD.
export C_INCLUDE_PATH="$work/genesis-plus-gx/libretro/deps/zlib-1.2.11${C_INCLUDE_PATH:+:$C_INCLUDE_PATH}"
build_core genesis-plus-gx b7714f7956e36403f4c064af7c78b903c975e6fb5f2e373c14389b92c2f49848 genesis_plus_gx \
    HAVE_CDROM=0 HAVE_CHD=0 FRONTEND_SUPPORTS_RGB565=1 GIT_VERSION=-51348f6
