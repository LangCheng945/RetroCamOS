#!/bin/sh
# Linux-only camera backend integration fixture (no physical camera required).
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
testdir=$(mktemp -d)
trap 'rm -rf -- "$testdir"' EXIT
mkdir "$testdir/empty" "$testdir/bin"
"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -pthread \
    -I"$root/src" "$root/src/camera.cpp" "$root/tests/csi-camera.cpp" -o "$testdir/check"
PATH="$testdir/empty" "$testdir/check" sim
PATH="$testdir/empty" "$testdir/check" missing
python=$(command -v python3)
printf '#!%s\n' "$python" > "$testdir/bin/rpicam-vid"
cat >> "$testdir/bin/rpicam-vid" <<'PY'
import os, sys, time
assert sys.argv[1:] == ['--nopreview', '--timeout', '0', '--codec', 'yuv420',
                         '--width', '640', '--height', '480', '--framerate', '12',
                         '--output', '-']
if os.getenv('RC_FIXTURE') != 'stall':
    size = 640 * 480
    data = bytes([82]) * size + bytes([90]) * (size // 4) + bytes([240]) * (size // 4)
    for i in range(0, len(data), 8191):
        sys.stdout.buffer.write(data[i:i + 8191])
        sys.stdout.buffer.flush()
# Keep the source open so the camera has to stop and reap it.
time.sleep(30)
PY
chmod +x "$testdir/bin/rpicam-vid"
PATH="$testdir/bin" "$testdir/check" color
PATH="$testdir/bin" RC_FIXTURE=stall "$testdir/check" stall
