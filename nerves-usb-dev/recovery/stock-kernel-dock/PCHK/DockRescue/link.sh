#!/bin/sh
# Temporary measurement service for a stock RG40XXV started from the handheld APPS menu.
set -eu
case "$(cat /mnt/vendor/board.ini 2>/dev/null || true):$(cat /proc/device-tree/model 2>/dev/null || true)" in
  *RG40*|*rg40*|*sun50iw9*|*sun50i*) ;;
  *) [ -d /emuelec/flycast ] || exit 1 ;;
esac
base=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
work=/tmp/rg-stock-perf
mkdir -p "$work";chmod 700 "$work"
exec >"$work/launch.log" 2>&1
cp "$base/usb-test-link" "$work/usb-test-link"
chmod 755 "$work/usb-test-link"
install -d -m 0700 -o root -g root /run/rg-stock-perf-auth
install -m 0600 -o root -g root "$base/approved.pub" /run/rg-stock-perf-auth/authorized_keys
mkdir -p /run/sshd
cat > "$work/sshd.conf" <<'CFG'
Port 22385
ListenAddress 127.0.0.1
HostKey /etc/ssh/ssh_host_ed25519_key
PidFile /tmp/rg-stock-perf/sshd.pid
PermitRootLogin prohibit-password
PubkeyAuthentication yes
StrictModes yes
AuthorizedKeysFile /run/rg-stock-perf-auth/authorized_keys
PasswordAuthentication no
ChallengeResponseAuthentication no
UsePAM no
X11Forwarding no
AllowTcpForwarding no
AllowAgentForwarding no
PermitTunnel no
Subsystem sftp internal-sftp
CFG
/usr/sbin/sshd -t -f "$work/sshd.conf"
/usr/sbin/sshd -E "$work/ssh.log" -f "$work/sshd.conf"
gbase=/sys/kernel/config
if [ ! -d "$gbase/usb_gadget" ]; then
 command -v modprobe >/dev/null && modprobe libcomposite || :
 mkdir -p "$gbase";mount -t configfs configfs "$gbase"
fi
g="$gbase/usb_gadget/rgstockperf"
mkdir -p "$g"
echo 0x1d6b > "$g/idVendor";echo 0x0104 > "$g/idProduct"
mkdir -p "$g/strings/0x409" "$g/configs/c.1/strings/0x409" "$g/functions/ffs.rgbench"
echo RG40XXV-STOCK-PERF > "$g/strings/0x409/serialnumber"
echo ANBERNIC > "$g/strings/0x409/manufacturer"
echo 'Stock benchmarking' > "$g/strings/0x409/product"
echo 'USB benchmark transport' > "$g/configs/c.1/strings/0x409/configuration"
mkdir -p "$work/usb"
mount -t functionfs rgbench "$work/usb"
"$work/usb-test-link" "$work/usb" "$work/ready" &
linkpid=$!
for unused in $(seq 1 60); do [ ! -e "$work/ready" ] || break;sleep .1;done
[ -e "$work/ready" ]
ln -s "$g/functions/ffs.rgbench" "$g/configs/c.1/ffs.rgbench"
udc=$(ls /sys/class/udc | head -1)
[ -n "$udc" ];echo "$udc" > "$g/UDC"
echo "$base" > "$work/assets"
wait "$linkpid"
