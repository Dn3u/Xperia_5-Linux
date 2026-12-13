#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
repo=$(cd -- "$here/../.." && pwd)

usage() {
    printf 'Usage: %s <modules-install-root> <empty-output-directory> [--radio-overlay DIR --radio-license FILE] [--sensor-assets DIR]\n' "${0##*/}" >&2
    exit 2
}
(( $# >= 2 )) || usage
module_root=$(realpath -e -- "$1")
output=$(realpath -e -- "$2")
shift 2
radio='' radio_license='' sensors=''
while (( $# )); do
    (( $# >= 2 )) || usage
    case "$1" in
        --radio-overlay) radio=$(realpath -e -- "$2") ;;
        --radio-license) radio_license=$(realpath -e -- "$2") ;;
        --sensor-assets) sensors=$(realpath -e -- "$2") ;;
        *) usage ;;
    esac
    shift 2
done
[[ -d "$output" && -z $(find "$output" -mindepth 1 -print -quit) ]] ||
    { printf 'Output directory must be empty.\n' >&2; exit 1; }
[[ -z "$radio" && -z "$radio_license" || -n "$radio" && -f "$radio_license" ]] || usage
if [[ -n "$sensors" && -z "$radio" ]]; then
    printf 'Sensor services require the locally prepared radio and firmware services.\n' >&2
    exit 1
fi
release=6.18.64-Xperia5
lib="$module_root/usr/lib/modules"
[[ -d "$lib" ]] || lib="$module_root/lib/modules"
module_tree="$lib/$release"
[[ -s "$module_tree/modules.order" && -s "$module_tree/modules.builtin" ]]
find "$module_tree" -type f -name '*.ko*' -print -quit | grep -q .
while IFS= read -r -d '' file; do
    [[ $(modinfo -F vermagic "$file") == "$release "* ]] ||
        { printf 'Module release mismatch: %s\n' "$file" >&2; exit 1; }
done < <(find "$module_tree" -type f -name '*.ko*' -print0)

work=$(mktemp -d)
trap 'find "$work" -depth -delete' EXIT
hardware="$work/hardware"
mkdir -p "$hardware" "$work/modules/usr/lib/modules" "$work/output"
for source in files bluetooth/files gnss/files; do
    cp -a "$repo/device/$source/." "$hardware/"
done
cp -a "$module_tree" "$work/modules/usr/lib/modules/"
stage_modules="$work/modules/usr/lib/modules/$release"
for name in build source; do
    if [[ -L "$stage_modules/$name" ]]; then unlink "$stage_modules/$name"; fi
done
ln -s usr/lib "$work/modules/lib"
depmod -b "$work/modules" "$release"
install -Dm0644 "$repo/device/tuned-ppd.conf" "$hardware/usr/share/xperia5/tuned/ppd.conf"
chmod 0700 "$hardware/etc/NetworkManager/system-connections"

link_unit() {
    local tree=$1 target=$2 relation=$3 unit=$4
    local dir="$tree/usr/lib/systemd/system"
    test -f "$dir/$unit"
    mkdir -p "$dir/$target.$relation"
    ln -s "../$unit" "$dir/$target.$relation/$unit"
}

link_unit "$hardware" timers.target wants xperia5-usb-startup-recover.timer
if [[ -n "$radio" ]]; then
    bash "$repo/tools/verify-radio-payload.sh" "$radio"
    install -Dm0644 "$radio_license" "$work/output/radio-payload.LICENSE"
    install -Dm0644 "$repo/device/radio-src/rmtfs/LICENSE" "$work/output/radio-rmtfs.LICENSE"
    install -Dm0644 "$repo/device/radio-src/tqftpserv/LICENSE" "$work/output/radio-tqftpserv.LICENSE"
    mkdir "$work/radio"
    cp -a "$radio/." "$work/radio/"
    link_unit "$work/radio" multi-user.target wants xperia5-radio.service
    link_unit "$hardware" multi-user.target wants xperia5-adsp-firmware.service
    link_unit "$hardware" sockets.target wants xperia5-gnss.socket
fi
if [[ -n "$sensors" ]]; then
    for payload in qrtr-all sensor-rpc.tar.gz; do
        test -f "$sensors/$payload" && test ! -L "$sensors/$payload"
    done
    test -x "$sensors/qrtr-all"
    readelf -h "$sensors/qrtr-all" | awk '/Machine:/ { valid = $NF == "AArch64" } END { exit !valid }'
    tar -tzf "$sensors/sensor-rpc.tar.gz" >/dev/null
    install -Dm0755 "$sensors/qrtr-all" "$hardware/usr/share/xperia5/sensors/qrtr-all"
    install -Dm0644 "$sensors/sensor-rpc.tar.gz" "$hardware/usr/share/xperia5/sensors/sensor-rpc.tar.gz"
    link_unit "$hardware" multi-user.target wants xperia5-sensors.service
    link_unit "$hardware" sleep.target requires xperia5-sensors-sleep.service
    deps_dir="$hardware/usr/lib/systemd/system/iio-sensor-proxy.service.d"
    test -f "$deps_dir/50-xperia5-sensors.conf"
else
    unlink "$hardware/usr/lib/systemd/system/iio-sensor-proxy.service.d/50-xperia5-sensors.conf"
fi

artifacts=(hardware modules)
radio_package='' radio_archive=''
if [[ -n "$radio" ]]; then
    artifacts+=(radio)
    radio_package=xperia5-radio
    radio_archive='radio.tar.zst radio-payload.LICENSE radio-rmtfs.LICENSE radio-tqftpserv.LICENSE'
fi
for artifact in "${artifacts[@]}"; do
    tar --sort=name --owner=0 --group=0 -C "$work" -cf - "$artifact" |
        zstd -q -3 -o "$work/output/$artifact.tar.zst"
done
cp "$here/support.xperia5-hardware.install" "$work/output/xperia5-hardware.install"
sed -e "s/@RADIO_PACKAGE@/$radio_package/" -e "s/@RADIO_ARCHIVE@/$radio_archive/" \
    "$here/support.PKGBUILD" > "$work/output/PKGBUILD"
(
    cd "$work/output"
    printf '\nsha256sums=(\n'
    checksums=(hardware.tar.zst modules.tar.zst)
    if [[ -n "$radio" ]]; then checksums+=(radio.tar.zst radio-payload.LICENSE radio-rmtfs.LICENSE radio-tqftpserv.LICENSE); fi
    sha256sum "${checksums[@]}" | awk '{printf "    \047%s\047\n", $1}'
    printf ')\n'
) >> "$work/output/PKGBUILD"
cp -a "$work/output/." "$output/"
