#!/bin/bash
set -euo pipefail

runtime=/run/xperia5-radio
assets=/usr/lib/xperia5-radio
state=/var/lib/xperia5-radio
modem=/sys/bus/platform/devices/4080000.remoteproc
umask 077

require_idle_modem() {
    local states=("$modem"/remoteproc/remoteproc*/state)
    (( ${#states[@]} == 1 )) && grep -qx offline "${states[0]}" &&
        [[ ! -e /sys/class/rmtfs/qcom_rmtfs_mem2 ]]
}

[[ $(pwd -P) == "$runtime" && $(stat -c '%u:%a' "$runtime") == 0:700 ]]
[[ $(stat -f -c %T "$runtime") == tmpfs ]]
case "${1:-}" in
    prepare)
        if ! require_idle_modem; then
            printf 'The Xperia modem and its memory pool must be idle\n' >&2
            exit 1
        fi
        [[ $(stat -c '%u:%a' "$state") == 0:700 && ! -L "$state" ]]
        for name in modem_fs1 modem_fs2 modem_fsg; do
            path="$state/$name"
            [[ -f "$path" && ! -L "$path" && $(stat -c '%u:%a' "$path") == 0:600 ]]
        done
        for name in modem_fs1 modem_fs2; do
            [[ $(stat -c '%s' "$state/$name") == 2097152 ]]
        done
        [[ -s "$state/modem_fsg" ]]
        find . -xdev -depth -mindepth 1 -delete
        cp -a -- "$assets/payload/." .
        if ! "$assets/stage-stock-firmware.sh" "$runtime/fw" "$runtime/SHA256SUMS"; then
            printf 'Required modem and WLAN firmware unavailable from modem_b\n' >&2
            exit 1
        fi
        vendor_root=/run/xperia5-firmware/vendor-b
        if ! findmnt -rn -o VFS-OPTIONS --mountpoint "$vendor_root" | grep -Eq '^ro(,|$)'; then
            printf 'Required read-only vendor_b mount is unavailable\n' >&2
            exit 1
        fi
        board="$vendor_root/etc/wifi/bdwlan.bin"
        board_dir="$runtime/fw/ath10k/WCN3990/hw1.0"
        ln -s "$board" "$board_dir/board.bin"
        "$assets/make-wcn3990-board.py" "$board" "$board_dir/board-2.bin"
        for vendor in sony qcom qca; do
            stock="/run/xperia5-firmware/linux/$vendor"
            if [[ -d "$stock" ]]; then
                ln -s "$stock" "$runtime/fw/$vendor"
            fi
        done
        # QSEECOM requests the trusted application by its unqualified name.
        for stock in /run/xperia5-firmware/linux/egista.{mdt,b00,b01,b02,b03,b04,b05,b06,b07}; do
            if [[ -f "$stock" ]]; then
                ln -s "$stock" "$runtime/fw/${stock##*/}"
            fi
        done
        ( cd "$runtime" && sha256sum --strict -c SHA256SUMS >/dev/null )
        install -d -m 0700 efs
        for name in modem_fs1 modem_fs2 modem_fsg; do
            install -m 0600 "$state/$name" "efs/$name"
        done
        sha256sum efs/modem_fs1 efs/modem_fs2 efs/modem_fsg >> SHA256SUMS
        ;;
    cleanup)
        if require_idle_modem; then
            find . -xdev -depth -mindepth 1 -delete
        else
            printf 'Preserving Wi-Fi runtime files while the modem or memory pool is active\n'
        fi
        ;;
    *) exit 2 ;;
esac
