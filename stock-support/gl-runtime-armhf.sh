#!/bin/sh
# Build a supplementary GL loader from Debian bookworm's signed armhf repository.
# Run in the Linux build container. The source firmware directory stays intact.
set -eu
out=${1:?Pass a new absolute output directory}
mkdir "$out"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
chmod 755 "$work"
cd "$work"
mkdir -p lists/partial packages root
echo 'deb [arch=armhf signed-by=/usr/share/keyrings/debian-archive-keyring.gpg] https://deb.debian.org/debian bookworm main' >sources.list
apt_read() {
    apt-get -qq -o APT::Architecture=armhf -o Dir::Etc::sourceparts=- \
      -o Dir::Etc::sourcelist="$work/sources.list" -o Dir::State::Lists="$work/lists" "$@"
}
apt_read update
cd packages
apt_read download libgl1 libglx0 libglvnd0 libx11-6 libxcb1 libxau6 libxdmcp6 libbsd0 libmd0
for deb in ./*.deb; do dpkg-deb -x "$deb" "$work/root"; done
sha256sum ./*.deb >"$out/debian-packages.sha256"
for lib in libGL.so.1 libGLX.so.0 libGLdispatch.so.0 libX11.so.6 libxcb.so.1 libXau.so.6 libXdmcp.so.6 libbsd.so.0 libmd.so.0; do
    path=$(find "$work/root" -name "$lib" | head -1)
    cp -L "$path" "$out/$lib"
done
