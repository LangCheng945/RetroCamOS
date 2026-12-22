#!/bin/sh
set -eu
dir=$(mktemp -d "$2/wifi.XXXXXX")
trap 'rm -rf "$dir"' EXIT
"$1" --wifi-demo --exercise-wifi --data "$dir/data" >"$dir/out.log" 2>&1
grep -Fx 'Wi-Fi demo exercised; no network access' "$dir/out.log"
test "$(find "$dir/data" -type f -name '*.ppm' | wc -l)" -eq 1
test "$(find "$dir/data" -type f | wc -l)" -eq 1
! grep -F 'qQ1!{' "$dir/out.log"
