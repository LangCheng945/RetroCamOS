#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
build=${RETROCAM_ARM_BUILD:-"$root/build-arm64"}
args=(-DRETROCAM_SDL=OFF -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=Release)
if [ "$(uname -m)" != aarch64 ]; then
    : "${RETROCAM_TOOLCHAIN_FILE:?Set RETROCAM_TOOLCHAIN_FILE to an ARM64 CMake toolchain with OpenCV and GIO sysroot}"
    args+=("-DCMAKE_TOOLCHAIN_FILE=$RETROCAM_TOOLCHAIN_FILE")
fi
cmake -S "$root" -B "$build" "${args[@]}" "$@"
cmake --build "$build" --parallel "${RETROCAM_JOBS:-$(nproc)}"
readelf -h "$build/retrocam" | grep -q 'Machine:.*AArch64'
