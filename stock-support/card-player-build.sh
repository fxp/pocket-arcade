#!/bin/sh
# CC=arm-linux-gnueabihf-gcc ./card-player-build.sh /path/to/card-player
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
player=${POCKET_PLAYER_SOURCE:-$here/../nerves-usb-dev/player}
cc=${CC:-arm-linux-gnueabihf-gcc}
out=${1:?Specify output executable}
"$cc" -std=gnu11 -O2 -Wall -Wextra -Werror -D_DEFAULT_SOURCE -D_FILE_OFFSET_BITS=64 \
    -Wl,-z,relro,-z,now -I"$player" "$here/card-player.c" "$player/retro_player.c" \
    "$player/platform.c" "$player/scores.c" -ldl -o "$out"
