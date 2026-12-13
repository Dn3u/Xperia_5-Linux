#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail
repo=$(cd -- "$(dirname -- "$0")/.." && pwd)
helpers=$(realpath -e -- "${1:?Missing directory of compiled AArch64 radio helpers}")
output=$(realpath -e -- "${2:?Missing empty output directory}")
[[ -d "$output" && -z $(find "$output" -mindepth 1 -print -quit) ]]
work=$(mktemp -d)
trap 'find "$work" -depth -delete' EXIT
cp -a "$repo/device/radio/." "$work/"
payload="$work/usr/lib/xperia5-radio/payload"
# Keep the reference hashes for firmware. Record the binaries from this build.
sed -i '/^[[:xdigit:]]\{64\}  fw\//!d' "$payload/SHA256SUMS"
for helper in qrtr-all tqftpserv-all observe-sony-services pool-watchdog memshare-pool rmtfs-readback; do
    LC_ALL=C readelf -h "$helpers/$helper" |
        awk '/Machine:/ { valid = $NF == "AArch64" } END { exit !valid }'
    install -m 0755 "$helpers/$helper" "$payload/$helper"
done
(
    cd "$payload"
    LC_ALL=C sha256sum qrtr-all tqftpserv-all observe-sony-services pool-watchdog memshare-pool rmtfs-readback >> SHA256SUMS
)
bash "$repo/tools/verify-radio-payload.sh" "$work"
cp -a "$work/." "$output/"
