#!/bin/sh
set -eu
here=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
container=${NERVES_CONTAINER:-rg40xxv-nerves-build-20261124}
build=$(docker exec "$container" mktemp -d /tmp/card-menu-XXXXXX)
trap 'docker exec "$container" rm -rf "$build"' EXIT
docker cp "$here/card-menu.c" "$container:$build/"
player="$here/../nerves-usb-dev/player"
for file in gallery.c gallery.h gallery-games.h; do docker cp "$player/$file" "$container:$build/"; done
docker exec -w "$build" "$container" sh -ec '
    set -- /root/.nerves/artifacts/nerves_toolchain_aarch64*/bin/aarch64-nerves-linux-gnu-gcc
    "$1" -std=c11 -O2 -static -s -Wall -Wextra -Wformat=2 -Werror card-menu.c gallery.c -o card-menu
'
if [ "$#" -gt 0 ]; then
    docker cp "$1" "$container:$build/catalog"
    docker exec -e POCKET_GALLERY=/project/rootfs_overlay/usr/local/share/pocket-ui/gallery.pak "$container" "$build/card-menu" --check "$build/catalog" "$build/preview.ppm"
    if [ "$#" -gt 1 ]; then docker cp "$container:$build/preview.ppm" "$2"; fi
fi
docker cp "$container:$build/card-menu" "$here/card-menu"
