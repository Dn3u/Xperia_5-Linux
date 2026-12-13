#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail

source_root=$(realpath -e -- "${1:?Specify an AArch64 Alpine root with buffyboard, eudev and font-terminus}")
initramfs=${2:?Specify the staged initramfs directory}
bundle="$initramfs/rescue/buffyboard"
install -d "$bundle/bin" "$bundle/lib" "$initramfs/lib" "$initramfs/usr/share"
install -m 0755 "$source_root/lib/ld-musl-aarch64.so.1" "$bundle/lib/"
ln -s ../rescue/buffyboard/lib/ld-musl-aarch64.so.1 "$initramfs/lib/ld-musl-aarch64.so.1"
ln -s ld-musl-aarch64.so.1 "$bundle/lib/libc.musl-aarch64.so.1"

install -m 0755 "$source_root/usr/bin/buffyboard" "$source_root/bin/udevadm" \
    "$source_root/sbin/udevd" "$bundle/bin/"
install -m 0644 "$source_root/usr/share/consolefonts/ter-132n.psf.gz" "$bundle/"
install -D -m 0644 "$source_root/usr/share/buffyboard/buffyboard.conf" \
    "$initramfs/usr/share/buffyboard/buffyboard.conf"
cp -a "$source_root/usr/share/libinput" "$initramfs/usr/share/"

# Keep the APK's musl libraries separate from the rescue filesystem tools.
files=("$bundle/bin/buffyboard" "$bundle/bin/udevadm" "$bundle/bin/udevd")
for (( index = 0; index < ${#files[@]}; index++ )); do
    header=$(readelf -h "${files[index]}")
    [[ $header == *AArch64* ]] || { printf 'Expected an AArch64 ELF: %s\n' "${files[index]}" >&2; exit 1; }
    dependencies=$(readelf -d "${files[index]}" | sed -n 's/.*Shared library: \[\([^]]*\)\].*/\1/p')
    for name in $dependencies; do
        [[ ! -e "$bundle/lib/$name" ]] || continue
        library="$source_root/usr/lib/$name"
        [[ -e $library ]] || library="$source_root/lib/$name"
        install -m 0644 "$library" "$bundle/lib/$name"
        files+=("$bundle/lib/$name")
    done
done
