#!/usr/bin/env sh
set -eu
target=$1
dynamic=$(readelf -d "$target/usr/bin/retrocam")
for library in $(printf '%s\n' "$dynamic" | sed -n 's/.*(NEEDED).*\[\([^]]*\)\].*/\1/p'); do
    if [ ! -e "$target/usr/lib/$library" ] && [ ! -e "$target/lib/$library" ]; then
        echo "RetroCam rootfs missing shared library: $library" >&2
        exit 1
    fi
done
units="$target/etc/systemd/system"
mkdir -p "$target/data" "$units/multi-user.target.wants"
# Access is provisioned exclusively with an authorized public key on RETRODATA.
# A non-locking impossible password hash allows sshd account checks while denying password authentication.
sed -i 's|^root:[^:]*:|root:$6$retrocam$disabled:|' "$target/etc/shadow"
for unit in retrocam.service retrocam-poweroff.path sshd.service systemd-networkd.service systemd-resolved.service; do
    ln -sf "/usr/lib/systemd/system/$unit" "$units/multi-user.target.wants/$unit"
done
mkdir -p "$target/usr/lib/retrocam"
if [ -x "$target/usr/sbin/bluetoothd" ] || [ -e "$target/usr/lib/systemd/system/bluetooth.service" ]; then
    test -x "$target/usr/bin/rpicam-vid" && test -x "$target/usr/bin/rpicam-hello" || {
        echo 'RetroCam full rootfs missing Raspberry Pi CSI camera tools' >&2
        exit 1
    }
    touch "$target/usr/lib/retrocam/full"
    ln -sf /usr/lib/systemd/system/wpa_supplicant@.service \
        "$units/multi-user.target.wants/wpa_supplicant@wlan0.service"
fi
