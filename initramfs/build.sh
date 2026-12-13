#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
busybox=$(realpath -e -- "${1:?Usage: build.sh <static AArch64 BusyBox> <output.cpio> [acm|adb-local-firmware] [rescue-tools-root] [buffyboard-root]}")
output=$(realpath -m -- "${2:?Specify the output archive}")
profile=${3:-acm}
compiler=${CC:-aarch64-linux-gnu-gcc}
scratch=$(mktemp -d)
trap 'find "$scratch" -depth -delete' EXIT

readelf -h "$busybox" | grep -q 'Machine:.*AArch64'
if readelf -l "$busybox" | grep -q 'INTERP'; then
    printf 'BusyBox must be statically linked.\n' >&2
    exit 1
fi
cp -a "$here/root/." "$scratch/"
case "$profile" in
    acm) ;;
    adb-local-firmware)
        patch --batch --forward --fuzz=0 -d "$scratch" -p1 < "$here/adb-local-firmware.patch"
        ;;
    *) printf 'Unknown initramfs profile: %s\n' "$profile" >&2; exit 1 ;;
esac
install -m 0755 "$busybox" "$scratch/bin/busybox"
ln -s busybox "$scratch/bin/sh"
mkdir -p "$scratch"/{dev,newroot,proc,run,sys,lib/firmware/qcom/sm8150}
if [[ -n ${4:-} ]]; then
    rescue_root=$(realpath -e -- "$4")
    mkdir -p "$scratch"/{rescue,usr/lib,etc}
    cp -a "$rescue_root/rescue/bin" "$scratch/rescue/"
    cp -a "$rescue_root/usr/lib/." "$scratch/usr/lib/"
    install -m 0644 "$rescue_root/etc/mke2fs.conf" "$scratch/etc/mke2fs.conf"
    ln -s ../usr/lib/ld-linux-aarch64.so.1 "$scratch/lib/ld-linux-aarch64.so.1"
fi
if [[ -n ${5:-} ]]; then
    "$here/stage-buffyboard.sh" "$5" "$scratch"
fi
chmod 0755 "$scratch/init" "$scratch/bin/"*
"$compiler" -O2 -static "$here/offline-charge-ui.c" -o "$scratch/bin/offline-charge-ui"
"$compiler" -O2 -static "$here/wait-power-key.c" -o "$scratch/bin/wait-power-key"
"$compiler" -O2 -static "$here/rescue-reboot.c" -o "$scratch/bin/reboot"
"$compiler" -Os -static -s "$here/mark-boot-success.c" -o "$scratch/bin/mark-boot-success"
mkdir -p -- "$(dirname -- "$output")"
(cd "$scratch" && find . -print0 | LC_ALL=C sort -z | cpio --null -o -H newc --owner=0:0 --quiet) > "$output"
