#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
variant=${1:-min}
case "$variant" in min|full|full_cloud) ;; *) echo "Usage: $0 [min|full|full_cloud]" >&2; exit 2;; esac

version=2025.02.10
out=${RETROCAM_OS_OUT:-"$root/build-os-$variant"}
cache=${RETROCAM_BUILD_CACHE:-"$root/build-cache"}
mkdir -p "$out" "$cache"
out=$(realpath "$out")
cache=$(realpath "$cache")
br=${BUILDROOT_SOURCE:-"$cache/buildroot-$version"}
if [ -z "${BUILDROOT_SOURCE:-}" ] && [ ! -d "$br" ]; then
    archive="buildroot-$version.tar.xz"
    curl --fail --location --retry 3 "https://buildroot.org/downloads/$archive" -o "$cache/$archive"
    (cd "$cache" && sha256sum -c <<< "167d8effc26f0e007f999e8713a721ffe952ed68823a86a89f54ded10f35cec6  $archive")
    tar -xJf "$cache/$archive" -C "$cache"
fi
make -C "$br" O="$out" BR2_EXTERNAL="$root/os" "retrocam_pi4_${variant}_defconfig"
make -C "$out" BR2_DL_DIR="$cache/dl" BR2_JLEVEL="${RETROCAM_JOBS:-$(nproc)}"
python3 "$root/scripts/check-image.py" "$out/images/retrocam-os.img"
(cd "$out/images" && sha256sum -c retrocam-os.img.sha256)
