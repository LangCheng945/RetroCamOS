#!/usr/bin/env bash
set -euo pipefail
# Run on the Pi after copying the built executable and checkout.
if [ "$(id -u)" -ne 0 ] || [ "$(uname -m)" != aarch64 ] || [ "$#" -ne 1 ]; then
    echo "Usage on an ARM64 Pi with systemd: sudo $0 /path/to/retrocam" >&2
    exit 2
fi
root=$(cd "$(dirname "$0")/.." && pwd)
if ! getent passwd retrocam >/dev/null; then
    useradd --system --user-group --home-dir /data/camera --shell /usr/sbin/nologin retrocam
fi
for group in video input; do
    if getent group "$group" >/dev/null; then usermod -aG "$group" retrocam; fi
done
install -d -o retrocam -g retrocam -m 0750 /data/camera
install -m 0755 "$1" /usr/bin/retrocam
install -D -m 0755 "$root/deploy/retrocam-launch" /usr/libexec/retrocam-launch
install -m 0644 "$root"/deploy/{retrocam.service,retrocam-poweroff.path,retrocam-poweroff.service} /etc/systemd/system/
systemctl daemon-reload
systemctl enable --now retrocam-poweroff.path retrocam.service
