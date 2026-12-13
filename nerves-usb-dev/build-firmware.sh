#!/bin/sh
# Run in a Linux Nerves build environment with the pinned Mix dependencies.
set -eu
cd "$(dirname "$0")"
: "${MIX_TARGET:=rg40xxv}"
export MIX_TARGET
if [ ! -s rootfs_overlay/usr/local/share/pocket-ui/gallery.pak ]; then
    python3 player/art/build-gallery.py
fi
for project in dock-shift starline-courier; do
    make -C "../$project"
done
python3 player/fetch-sources.py
mkdir -p rootfs_overlay/usr/local/bin rootfs_overlay/usr/local/lib
mix deps.get
cc=${CC:-}
if [ -z "$cc" ]; then
    for path in "$HOME"/.nerves/artifacts/nerves_toolchain_aarch64_nerves_linux_gnu-*/bin/aarch64-nerves-linux-gnu-gcc; do
        [ -x "$path" ] && cc=$path
    done
fi
[ -n "$cc" ] || { echo "Set CC to the Nerves AArch64 Linux cross compiler" >&2; exit 1; }
CC="$cc" ./player/build-fceumm.sh
CC="$cc" ./player/build-hd-cores.sh
CC="$cc" ./player/build-handheld-cores.sh
make -B -C player pocket-player CC="$cc"
install -m 0755 player/pocket-player rootfs_overlay/usr/local/bin/pocket-player
games=rootfs_overlay/usr/local/share/pocket-games
mkdir -p "$games"
install -m 0644 ../dock-shift/DockShift.gb ../starline-courier/StarlineCourier.gb "$games/"
mix firmware
