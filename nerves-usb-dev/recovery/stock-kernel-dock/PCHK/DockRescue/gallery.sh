#!/bin/bash
set -eu
assets=$1
work=$2
player="$work/runtime"
mkdir -p "$player" "$work/data/pocket-arcade/Roms/GB" "$work/player-tmp"
mount -t squashfs -o loop,ro /mnt/mmc/PCHK/RUNTIME.SQ "$player"
for dir in dev sys proc; do mount --rbind "/$dir" "$player/$dir"; done
mount --bind "$work/data" "$player/data"
mount --bind "$work/player-tmp" "$player/tmp"
library=/mnt/mmc/PocketArcade
if [ -d "$library/Roms" ]; then
    mount --bind "$library" "$player/data/pocket-arcade"
else
    cp "$assets/DockShift.gb" "$work/data/pocket-arcade/Roms/GB/DockShift.gb"
fi
exec chroot "$player" /usr/local/bin/pocket-player /data/pocket-arcade/Roms/GB
