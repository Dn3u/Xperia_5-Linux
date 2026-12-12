#!/bin/bash
set -euo pipefail
export LC_ALL=C
qrtr=qrtr://0

operating_mode() {
    local target=$1 response
    for attempt in {1..8}; do
        response=$(timeout 4 qmicli -d "$qrtr" --dms-get-operating-mode 2>&1 || :)
        if grep -Fq "Mode: '$target'" <<<"$response"; then return; fi
        sleep 1
    done
    printf 'The modem did not enter %s mode\n' "$target" >&2
    return 1
}

if [[ ${1:-} == offline ]]; then
    timeout 8 qmicli -d "$qrtr" --dms-set-operating-mode=low-power
    operating_mode low-power
    exit
fi

for attempt in {1..15}; do
    status=$(timeout 4 qmicli -d "$qrtr" --uim-get-card-status 2>&1 || :)
    if grep -Fq "Application state: 'ready'" <<<"$status" &&
        ! grep -Eq "Application state: '(detected|check-personalization-state)'" <<<"$status"; then
        break
    fi
    if (( attempt == 15 )); then
        echo 'The SIM has not finished initialization' >&2
        exit 1
    fi
    sleep 1
done
for mode in low-power online; do
    timeout 8 qmicli -d "$qrtr" --dms-set-operating-mode="$mode"
    operating_mode "$mode"
done
