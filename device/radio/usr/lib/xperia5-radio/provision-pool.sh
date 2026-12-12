#!/bin/bash
set -euo pipefail

modem=/sys/bus/platform/devices/4080000.remoteproc
device=efc00000.modem-memshare
driver=/sys/bus/platform/drivers/qcom_rmtfs_mem
enable=/sys/module/rmtfs_mem/parameters/stock_memshare_enable
pool=/sys/class/rmtfs/qcom_rmtfs_mem2

grep -Fxq offline "$modem"/remoteproc/remoteproc*/state
[[ $(cat "$enable") == N ]]
[[ ! -L /sys/bus/platform/devices/$device/driver && ! -e "$pool" && ! -e /dev/qcom_rmtfs_mem2 ]]
trap 'printf "N\n" > "$enable"' EXIT
printf 'Y\n' >"$enable"
printf '%s\n' "$device" >"$driver/bind"
[[ $(cat "$pool/phys_addr") == 0x00000000efc00000 ]]
[[ $(cat "$pool/size") == 0x0000000000500000 && ! -e /dev/qcom_rmtfs_mem2 ]]
echo 'Modem-only memory pool ready'
