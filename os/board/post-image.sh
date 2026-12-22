#!/usr/bin/env bash
set -euo pipefail
board=$(dirname "$(realpath "$0")")
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/root" "$tmp/data" "$BINARIES_DIR/rpi-firmware/overlays"
dtc -@ -I dts -O dtb -o "$BINARIES_DIR/rpi-firmware/overlays/retrocam-panel.dtbo" "$board/panel-overlay.dts"
test -s "$BINARIES_DIR/rpi-firmware/overlays/vc4-kms-v3d.dtbo"
mkdir -p "$tmp/data"/{camera,ssh,wifi,bluetooth}
chmod 0700 "$tmp/data"/{ssh,wifi,bluetooth}
rm -f "$BINARIES_DIR/data.ext4"
mke2fs -q -t ext4 -F -L RETRODATA -d "$tmp/data" "$BINARIES_DIR/data.ext4" 128M
debugfs -w -R "set_inode_field /camera uid 320" "$BINARIES_DIR/data.ext4"
debugfs -w -R "set_inode_field /camera gid 320" "$BINARIES_DIR/data.ext4"
if test -f "$TARGET_DIR/usr/libexec/retrocam-drive/retrocam_drive_worker.py"; then
    debugfs -w -R "mkdir /camera/drive-queue" "$BINARIES_DIR/data.ext4"
    debugfs -w -R "set_inode_field /camera/drive-queue uid 320" "$BINARIES_DIR/data.ext4"
    debugfs -w -R "set_inode_field /camera/drive-queue gid 320" "$BINARIES_DIR/data.ext4"
    debugfs -w -R "set_inode_field /camera/drive-queue mode 040700" "$BINARIES_DIR/data.ext4"
fi
genimage --rootpath "$tmp/root" --tmppath "$tmp/genimage" --inputpath "$BINARIES_DIR" \
    --outputpath "$BINARIES_DIR" --config "$board/genimage.cfg"
(cd "$BINARIES_DIR" && sha256sum retrocam-os.img > retrocam-os.img.sha256)
