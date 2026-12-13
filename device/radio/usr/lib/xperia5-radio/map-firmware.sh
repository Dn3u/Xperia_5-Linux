#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail
export LC_ALL=C

root=/run/xperia5-firmware
firmware="$root/linux"
manifest="$(dirname "$0")/stock-firmware.map"
stage=$(mktemp -d "$root/.linux.XXXXXX")
trap 'if [[ -n $stage ]]; then find "$stage" -depth -delete; fi' EXIT

map_family() {
    local family=$1 label=$2 mount=$3 directory=$4
    local device sysfs checksums checksum file target
    device=$(readlink -e "/dev/disk/by-partlabel/$label") || return 1
    sysfs=$(readlink -e "/sys/class/block/${device##*/}") || return 1
    [[ $sysfs == */1d84000.ufshc/* && -f $sysfs/partition ]] || return 1
    [[ $(findmnt -rn -M "$root/$mount" -o MAJ:MIN) == "$(<"$sysfs/dev")" &&
        $(findmnt -rn -M "$root/$mount" -o VFS-OPTIONS) =~ ^ro(,|$) ]] || return 1
    checksums=$(awk -v family="$family" '$1 == family { print $2, $3 }' "$manifest")
    [[ -n $checksums ]] || return 1
    (cd "$root/$mount/$directory" && sha256sum --strict --quiet -c - <<<"$checksums") || return 1
    while read -r checksum file target; do
        mkdir -p "$stage/$(dirname "$target")" || return 1
        ln -s "$root/$mount/$directory/$file" "$stage/$target" || return 1
    done < <(awk -v family="$family" '$1 == family { print $2, $3, $4 }' "$manifest")
}

mapped=0
for family in adsp slpi venus bluetooth gpu zap ipa egista; do
    case "$family" in
        bluetooth) volume=bluetooth_b; mount=bluetooth; directory=image ;;
        gpu|zap|ipa|egista) volume=vendor_b; mount=vendor-b; directory=firmware ;;
        *) volume=modem_b; mount=modem; directory=image ;;
    esac
    if map_family "$family" "$volume" "$mount" "$directory"; then
        mapped=$((mapped + 1))
    else
        printf 'Could not map verified %s firmware from %s\n' "$family" "$volume" >&2
    fi
done
(( mapped > 0 ))

if [[ -d $firmware && ! -L $firmware ]]; then
    # Older boot images can create the directory before systemd starts.
    cp -a "$stage/." "$firmware/"
else
    chmod 0755 "$stage"
    pending="$stage/.publish"
    ln -s "${stage##*/}" "$pending"
    mv -Tf "$pending" "$firmware"
    stage=''
fi
printf '%s' "$firmware" > /sys/module/firmware_class/parameters/path
