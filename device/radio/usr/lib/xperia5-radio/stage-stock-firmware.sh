#!/bin/bash
set -euo pipefail

export LC_ALL=C
destination=${1:?Missing firmware directory}
manifest=${2:?Missing firmware manifest}
source=/usr/lib/xperia5-firmware/radio

checksums=$(awk '$2 ~ /^fw\/(modem\.(mdt|b[0-9][0-9])|wlanmdsp\.mbn)$/ {
    sub(/^fw\//, "", $2)
    print $1, $2
}' "$manifest")
[[ -n "$checksums" ]]
(cd "$source" && sha256sum --strict --quiet -c - <<<"$checksums")
install -d "$destination"
while read -r _ name; do
    ln -sfnT -- "$source/$name" "$destination/$name"
done <<<"$checksums"
board_dir=ath10k/WCN3990/hw1.0
install -d "$destination/$board_dir"
ln -sfnT -- "$source/firmware-5.bin" "$destination/$board_dir/firmware-5.bin"
