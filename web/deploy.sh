#!/usr/bin/env bash
#
# Deploy the zilOS web terminal on a Debian/Ubuntu box.
#
#   sudo ./deploy.sh /path/to/zilos-autoinstall.iso /path/to/zilos-v1.2.1.iso
#
# args:
#   $1  autoinstall ISO  -> used once to build the golden disk image
#   $2  runtime ISO      -> what the VM actually boots (optional, defaults to $1)
#
# What it does:
#   1. installs the app into /opt/zilos-web (node + ws, page, ISO)
#   2. creates a 64 MB disk image, installs zilOS into it unattended, and keeps
#      it as disk.golden.img (that is what "Factory reset" restores)
#   3. installs + starts the systemd unit on port 31980
#
# Tunnel/DNS side: add an ingress hostname pointing at http://127.0.0.1:31980
# (see docs/WEB-TERMINAL.md).

set -euo pipefail

INSTALL_ISO="${1:-}"
RUN_ISO="${2:-$INSTALL_ISO}"
DEST=/opt/zilos-web
SRC="$(cd "$(dirname "$0")" && pwd)"

if [ -z "$INSTALL_ISO" ] || [ ! -f "$INSTALL_ISO" ]; then
    echo "usage: $0 <zilos-autoinstall.iso> [zilos-runtime.iso]" >&2
    exit 1
fi

command -v node >/dev/null || { echo "node is required" >&2; exit 1; }
command -v qemu-system-i386 >/dev/null || { echo "qemu-system-i386 is required" >&2; exit 1; }

echo "[1/4] installing app into $DEST"
mkdir -p "$DEST/public" /run/zilos-web
cp "$SRC/server.js" "$SRC/package.json" "$DEST/"
cp "$SRC/public/index.html" "$DEST/public/"
cp "$RUN_ISO" "$DEST/zilos.iso"
(cd "$DEST" && npm install --silent --omit=dev)

echo "[2/4] building a golden disk image with zilOS installed"
rm -f "$DEST/disk.img" "$DEST/disk.golden.img"
dd if=/dev/zero of="$DEST/disk.img" bs=1M count=64 status=none

timeout 90 qemu-system-i386 -m 64 -display none -no-reboot \
    -serial file:/tmp/zilos-web-install.log \
    -cdrom "$INSTALL_ISO" -boot d \
    -drive "file=$DEST/disk.img,format=raw,if=ide" \
    -netdev user,id=n0 -device rtl8139,netdev=n0 || true

if grep -q "Unattended install done" /tmp/zilos-web-install.log 2>/dev/null; then
    echo "  install ok: $(grep -o 'network=[a-z]*' /tmp/zilos-web-install.log | head -1)"
else
    echo "  WARNING: no unattended install detected in the log."
    echo "  Make sure \$1 is the zilos-autoinstall.iso (built with 'make iso-test')."
fi

cp "$DEST/disk.img" "$DEST/disk.golden.img"

echo "[3/4] installing the systemd unit"
install -m 0644 "$SRC/zilos-web.service" /etc/systemd/system/zilos-web.service
systemctl daemon-reload
systemctl enable --now zilos-web

echo "[4/4] done"
sleep 6
curl -s http://127.0.0.1:31980/api/status || true
echo
echo "local:  http://127.0.0.1:31980"
echo "public: add a tunnel ingress hostname -> http://127.0.0.1:31980"