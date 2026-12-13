#!/bin/sh
# Build against the handheld's EGL/GLES/GBM, then exercise the built plugin on native Mesa.
set -eu
here=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
container=${NERVES_CONTAINER:-rg40xxv-nerves-build-20261124}
build=$(docker exec "$container" mktemp -d /tmp/card-gl-XXXXXX)
trap 'docker exec "$container" rm -rf "$build"' EXIT
for file in card-gl.h card-gl.c card-gl-check.c; do docker cp "$here/$file" "$container:$build/"; done
docker exec -w "$build" "$container" sh -ec '
    set -- /root/.nerves/artifacts/nerves_toolchain_aarch64*/bin/aarch64-nerves-linux-gnu-gcc
    cross=$1
    set -- /root/.nerves/artifacts/nerves_system_rg40xxv-*/staging
    sys=$1
    "$cross" --sysroot="$sys" -std=gnu11 -O2 -Wall -Wextra -Werror -I/project/player \
        -I"$sys/usr/include/libdrm" -fPIC -shared -Wl,-z,defs,-z,relro,-z,now,-soname,card-gl.so \
        card-gl.c -lEGL -lGLESv2 -lgbm -ldrm -ldl -o card-gl.so
    cc -std=gnu11 -O2 -Wall -Wextra -Werror -I/project/player -idirafter "$sys/usr/include" \
        card-gl-check.c -L. -l:card-gl.so -l:libGLESv2.so.2 -Wl,-rpath,"$PWD" -o check
    LIBGL_ALWAYS_SOFTWARE=1 ./check
    MESA_GLES_VERSION_OVERRIDE=2.0 LIBGL_ALWAYS_SOFTWARE=1 ./check --es2-only
'
docker cp "$container:$build/card-gl.so" "$here/card-gl.so"
