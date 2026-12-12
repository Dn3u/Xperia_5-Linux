#!/bin/bash
set -euo pipefail

export LC_ALL=C
destination=${1:?Missing firmware directory}
manifest=${2:?Missing firmware manifest}
# Validate the complete set before replacing any of the packaged files.
checksums=$(awk '$2 ~ /^fw\/(modem\.(mdt|b[0-9][0-9])|wlanmdsp\.mbn)$/ {
    sub(/^fw\//, "", $2)
    print $1, $2
}' "$manifest")
[[ -n "$checksums" ]]
label=modem_b
source=/run/xperia5-firmware/modem
device=$(readlink -e "/dev/disk/by-partlabel/$label")
[[ -b "$device" ]]
sysfs=$(readlink -e "/sys/class/block/${device##*/}")
[[ "$sysfs" == */1d84000.ufshc/* && -f "$sysfs/partition" ]]
[[ $(lsblk -dn -o PARTLABEL "$device") == "$label" ]]
[[ $(findmnt -nr -M "$source" -o MAJ:MIN) == "$(cat "$sysfs/dev")" ]]
[[ $(findmnt -nr -M "$source" -o VFS-OPTIONS) == ro,* ]]
(cd "$source/image" && sha256sum --strict --quiet -c - <<<"$checksums")
while read -r _ name; do
    ln -sfnT -- "$source/image/$name" "$destination/$name"
done <<<"$checksums"
printf 'Verified modem and WLAN firmware from UFS %s\n' "$label"
