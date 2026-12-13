#!/bin/sh
# Build the GBA and PC Engine cartridge cores on Linux, using a native or Nerves toolchain.
set -eu
cd "$(dirname "$0")"
: "${CC:?Set CC to the Linux C compiler}"
case $CC in
    *gcc) cxx=${CC%gcc}g++ ;;
    *clang) cxx=${CC%clang}clang++ ;;
    *) cxx=c++ ;;
esac
CXX=${CXX:-$cxx}
dest=${CORE_OUTPUT_DIR:-../rootfs_overlay/usr/local/lib}
jobs=${JOBS:-4}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$dest"

extract() {
    folder=$1
    digest=$2
    archive="vendor/$folder/$digest.tar.gz"
    echo "$digest  $archive" | sha256sum --check --status
    mkdir "$work/$folder"
    tar -xzf "$archive" --strip-components=1 -C "$work/$folder"
}
extract beetle-pce-fast 6832f9c4b3b960d30f9019d54a64224a0cd4717b18cc45eb0e7ba65115d39934
prefix_map="-ffile-prefix-map=$work=/usr/src/pocket-arcade/cores"
LDFLAGS="${LDFLAGS:+$LDFLAGS }-Wl,-s" make -C "$work/beetle-pce-fast" -j"$jobs" platform=unix \
    CC="$CC $prefix_map" CXX="$CXX $prefix_map" GIT_VERSION=-4cf066e HAVE_CDROM=0 HAVE_CHD=0
install -m 0755 "$work/beetle-pce-fast/mednafen_pce_fast_libretro.so" "$dest/mednafen_pce_fast_libretro.so"

extract mgba 5cbf639e527fb586bf33e14d59037eab35f78f45154e0b79c784fff474c3bc37
cmake -S "$work/mgba" -B "$work/build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_SYSTEM_NAME=Linux \
    -DCMAKE_C_COMPILER="$CC" -DCMAKE_CXX_COMPILER="$CXX" -DCMAKE_C_FLAGS="$prefix_map" \
    -DCMAKE_SHARED_LINKER_FLAGS="-Wl,-s" -DCMAKE_SKIP_RPATH=ON \
    -DLIBMGBA_ONLY=ON -DBUILD_LIBRETRO=ON -DM_CORE_GBA=ON -DM_CORE_GB=ON
cmake --build "$work/build" --target mgba_libretro --parallel "$jobs"
install -m 0755 "$work/build/mgba_libretro.so" "$dest/mgba_libretro.so"
