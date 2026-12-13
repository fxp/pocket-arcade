#!/bin/sh
set -eu
here=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
container=${NERVES_CONTAINER:-rg40xxv-nerves-build-20261124}
work=$(docker exec "$container" mktemp -d /tmp/card-launch-XXXXXX)
trap 'docker exec "$container" rm -rf "$work"' EXIT
docker cp "$here/card-launch.c" "$container:$work/"
docker cp "$here/card-ports.h" "$container:$work/"
docker exec -w "$work" "$container" gcc -Wall -Wextra -Werror -O2 -static -s card-launch.c -o card-launch -lminizip -lz
docker cp "$container:$work/card-launch" "$here/card-launch"
