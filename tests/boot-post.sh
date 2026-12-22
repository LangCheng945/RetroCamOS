#!/bin/sh
set -eu
dir=$(mktemp -d "$2/post.XXXXXX")
trap 'rm -rf "$dir"' EXIT
"$1" --boot --frames 2 --data "$dir/good" >"$dir/healthy.log" 2>&1
grep -Fx 'POST Display: SIMULATED' "$dir/healthy.log"
grep -Fx 'POST Camera: SIMULATED' "$dir/healthy.log"
grep -Fx 'POST Bluetooth: NOT CHECKED' "$dir/healthy.log"
grep -Fx 'POST Printer: QUEUE ONLY' "$dir/healthy.log"
grep -Fx 'POST Storage: WRITABLE' "$dir/healthy.log"
test -z "$(find "$dir/good" -type f -print)"
touch "$dir/bad"
"$1" --boot --frames 2 --data "$dir/bad" >"$dir/degraded.log" 2>&1
grep -Fx 'POST Storage: NOT WRITABLE' "$dir/degraded.log"
