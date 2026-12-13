#!/bin/sh
set -eu
cd "$(dirname "$0")"
: "${CC:?select the target C compiler}"
archive=vendor/fceumm/source.tar.gz
dest=${CORE_OUTPUT_DIR:-../rootfs_overlay/usr/local/lib}
mkdir -p "$dest"
echo "2e4c1dd61f20d5686d1dc6f7484ff7bad1e8140c5b17254b59c846e908f689a2  $archive" | sha256sum -c -
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
tar -xzf "$archive" -C "$work" --strip-components=1
make -j4 -C "$work" -f Makefile.libretro platform=unix CC="$CC" WANT_32BPP=1 HAVE_NTSC=0 HAVE_HDPACK=0
install -m 0755 "$work/fceumm_libretro.so" "$dest/fceumm_libretro.so"
