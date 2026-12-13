#!/bin/bash
# Check the common radio payload before assembling a package or installing it.
set -euo pipefail

if (( $# != 1 )); then
    printf 'Usage: %s <assembled-wifi-overlay>\n' "$0" >&2
    exit 2
fi
overlay=$(realpath -e -- "$1")
assets="$overlay/usr/lib/xperia5-radio"
unit=usr/lib/systemd/system/xperia5-radio.service
if [[ ! -f "$overlay/$unit" || -L "$overlay/$unit" || ! -d "$assets" || -L "$assets" ]]; then
    printf 'Expected a regular Xperia radio service and an assets directory\n' >&2
    exit 1
fi
for script in runtime.sh radio.sh provision-pool.sh stage-stock-firmware.sh sony-runtime.sh sony-qmi.py sony-online.sh make-wcn3990-board.py; do
    test -x "$assets/$script"
done
for helper in qrtr-all tqftpserv-all observe-sony-services pool-watchdog memshare-pool rmtfs-readback; do
    if [[ ! -x "$assets/payload/$helper" ]]; then
        printf 'Missing radio helper %s. Build device/radio-src and run tools/prepare-radio-overlay.sh.\n' "$helper" >&2
        exit 1
    fi
done
test -z "$(find "$assets" ! -type d ! -type f -print -quit)"
test -z "$(find "$assets" -mindepth 1 -maxdepth 1 ! -name payload \
    ! -name runtime.sh ! -name radio.sh ! -name provision-pool.sh \
    ! -name stage-stock-firmware.sh \
    ! -name sony-runtime.sh ! -name sony-qmi.py ! -name sony-online.sh ! -name make-wcn3990-board.py -print -quit)"
if [[ -n "$(find "$assets" \( -name efs -o -name 'modem_fs*' -o -name modem_fsg \
    -o -name bluetooth-address -o -name wifi-address -o -name wifi-association.env \) -print -quit)" ]]; then
    printf 'The Xperia radio payload includes device-specific state\n' >&2
    exit 1
fi
(
    cd "$assets/payload"
    export LC_ALL=C
    names=()
    record='^[[:xdigit:]]{64} [ *]([[:alnum:]_.-]+(/[[:alnum:]_.-]+)*)$'
    while IFS= read -r line || [[ -n "$line" ]]; do
        if ! [[ "$line" =~ $record ]]; then
            printf 'Invalid entry in the Xperia radio manifest\n' >&2
            exit 1
        fi
        name=${BASH_REMATCH[1]}
        case "/$name/" in
            */../*|*/./*)
                printf 'Noncanonical path in the Xperia radio manifest\n' >&2
                exit 1
                ;;
        esac
        names+=("$name")
    done < SHA256SUMS
    # Files supplied by the local firmware package stay in the runtime checksum manifest.
    packaged_firmware='^fw/(modem\.(mdt|b[0-9][0-9])|wlanmdsp\.mbn|ath10k/WCN3990/hw1\.0/(board(-2)?|firmware-5)\.bin)$'
    manifest_names=$(printf '%s\n' "${names[@]}" | grep -Ev "$packaged_firmware" | sort)
    payload_names=$(find . -type f ! -path './SHA256SUMS' -printf '%P\n' | sort)
    if [[ "$manifest_names" != "$payload_names" ]]; then
        printf 'The Xperia radio payload and manifest list different files\n' >&2
        exit 1
    fi
    grep -Ev "^[[:xdigit:]]{64} [ *]${packaged_firmware#^}" SHA256SUMS |
        sha256sum --strict --quiet -c -
)
