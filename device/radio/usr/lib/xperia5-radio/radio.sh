#!/bin/bash
set -euo pipefail
export LC_ALL=C PATH=/usr/sbin:/usr/bin:/sbin:/bin

work=$(pwd -P)
[[ "$work" == /run/xperia5-radio ]]
[[ $(stat -c '%u:%a' "$work") == 0:700 && $(stat -f -c %T "$work") == tmpfs ]]
modem=/sys/bus/platform/devices/4080000.remoteproc
state=$(realpath "$modem"/remoteproc/remoteproc*/state)
recovery=${state%/*}/recovery
[[ $(cat "$state") == offline ]]
[[ $(cat "${state%/*}/firmware") == modem.mdt ]]
[[ $(cat /sys/class/rmtfs/qcom_rmtfs_mem1/phys_addr) == 0x00000000f0101000 ]]
[[ -c /dev/qcom_rmtfs_mem1 && ! -e /dev/qcom_rmtfs_mem2 ]]
for file in efs/modem_fs1 efs/modem_fs2; do
    [[ $(stat -c '%a:%s' "$file") == 600:2097152 ]]
done
sha256sum -c SHA256SUMS >/dev/null
firmware_path=/sys/module/firmware_class/parameters/path
old_path=$(cat "$firmware_path")
old_recovery=$(cat "$recovery")
pool=efc00000.modem-memshare
platform=/sys/bus/platform/devices/$pool
driver=/sys/bus/platform/drivers/qcom_rmtfs_mem
parameter=/sys/module/rmtfs_mem/parameters/stock_memshare_enable
[[ $(cat "$parameter") == N && ! -L "$platform/driver" && ! -e /sys/class/rmtfs/qcom_rmtfs_mem2 ]]
units=()
modem_start=0
iface=""
assets=/usr/lib/xperia5-radio
sony_loop=
cleanup_failed() {
    printf '%s failed (%d)\n' "$1" "$2" >&2
    status=1
}
cleanup_step() {
    local step=$1
    shift
    "$@" || cleanup_failed "$step" "$?"
}
cleanup() {
    local status=$? modem_state
    set +e
    if (( modem_start )); then
        modem_state=$(cat "$state")
        if [[ "$modem_state" == running && -n "$iface" && -e "/sys/class/net/$iface" ]]; then
            echo "Quiescing $iface before modem stop"
            cleanup_step 'Quiescing WLAN' timeout 8 ip link set dev "$iface" down
        fi
        if [[ "$modem_state" != offline ]]; then
            echo "Stopping modem ($modem_state)"
            printf 'stop\n' >"$state" || cleanup_failed 'Stopping the modem' "$?"
        fi
        if [[ $(cat "$state") != offline ]]; then
            echo 'Modem is still online. Its memory and AP services remain assigned.' >&2
            exit 1
        fi
    fi
    if (("${#units[@]}")); then cleanup_step 'Stopping the radio helper units' systemctl stop "${units[@]}"; fi
    if [[ -n "$sony_loop" ]]; then
        cleanup_step 'Detaching the private TA copy' losetup -d "$sony_loop"
    fi
    if [[ $(cat "$state") == offline && -L "$platform/driver" ]]; then
        printf '%s\n' "$pool" >"$driver/unbind" || cleanup_failed 'Unbinding the modem memory pool' "$?"
    fi
    printf 'N\n' >"$parameter" || cleanup_failed 'Disabling the modem memory pool' "$?"
    printf '%s\n' "$old_recovery" >"$recovery" || cleanup_failed 'Restoring remoteproc recovery' "$?"
    printf '%s\0' "$old_path" >"$firmware_path" || cleanup_failed 'Restoring the firmware search path' "$?"
    printf 'modem=%s memshare_bound=%s cleanup_status=%d\n' "$(cat "$state")" "$(test -L "$platform/driver" && echo yes || echo no)" "$status"
    exit "$status"
}
trap cleanup EXIT
trap 'exit 0' TERM
trap 'exit 130' INT

services=$(./qrtr-all)
if grep -Eq '^service=0x(1000|e3|e4|e6|e|34) .*node=1 ' <<<"$services"; then
    echo 'A required local QRTR service is already registered'
    exit 1
fi
grep -Eq '^service=0x40 .*node=1 ' <<<"$services"
./pool-watchdog
[[ $(cat /sys/class/rmtfs/qcom_rmtfs_mem2/phys_addr) == 0x00000000efc00000 ]]
[[ ! -e /dev/qcom_rmtfs_mem2 ]]

printf '%s' "$work/fw" >"$firmware_path"
printf 'disabled\n' >"$recovery"
launch() {
    local unit="xperia5-radio-$1"
    shift
    # The modem must finish shutting down before its AP helpers are stopped.
    systemd-run --quiet --collect --unit="$unit" --property=DefaultDependencies=no \
        --property=WorkingDirectory="$work" --property=NoNewPrivileges=yes "$@"
    units+=("$unit")
}
launch rmtfs -p DevicePolicy=closed -p 'DeviceAllow=/dev/qcom_rmtfs_mem1 rw' "$work/rmtfs-readback" -r -o "$work/efs"
launch memshare -p DevicePolicy=closed -p "InaccessiblePaths=$work/efs" "$work/memshare-pool"

sony_ready() {
    local service
    for service in e3 e4 e5 e6; do
        grep -Eq "^service=0x$service .*node=1 " <<<"$1" || return 1
    done
}

sony_online=0
if [[ -x /usr/lib/xperia5-firmware/android-runtime/linker64 ]] &&
    sony_loop=$("$assets/sony-runtime.sh" "$work/sony"); then
    if launch sony -p DevicePolicy=closed -p "DeviceAllow=$sony_loop rw" \
        -p ProtectSystem=strict -p ProtectKernelTunables=yes \
        -p "InaccessiblePaths=/proc/sysrq-trigger $work/efs" \
        -p "TemporaryFileSystem=/dev/socket:mode=0755" \
        -p "RestrictAddressFamilies=AF_UNIX AF_QIPCRTR" \
        -p "CapabilityBoundingSet=CAP_CHOWN CAP_SETUID CAP_SETGID CAP_BLOCK_SUSPEND CAP_KILL" \
        /usr/bin/python3 "$assets/sony-qmi.py" "$work/sony" "$sony_loop"; then
        for attempt in {1..8}; do
            if sony_ready "$(./qrtr-all)"; then sony_online=1; break; fi
            sleep 1
        done
    fi
    if (( ! sony_online )); then
        if [[ "${units[-1]}" == xperia5-radio-sony ]]; then
            systemctl stop xperia5-radio-sony.service
            unset 'units[-1]'
        fi
        losetup -d "$sony_loop"
        sony_loop=
    fi
fi
if (( ! sony_online )); then
    launch sony -p PrivateDevices=yes -p "InaccessiblePaths=$work/efs" "$work/observe-sony-services" --report-unavailable
fi
for instance in {1..10}; do
    launch "tftp-$instance" -p DevicePolicy=closed -p "InaccessiblePaths=$work/efs" "$work/tqftpserv-all" -i "$instance"
done

for attempt in {1..8}; do
    services=$(./qrtr-all)
    count=$(awk '/^service=0x1000 .*node=1 / {n++} END {print n+0}' <<<"$services")
    if [[ $count == 10 ]] && grep -Eq '^service=0xe .*node=1 ' <<<"$services" && grep -Eq '^service=0x34 .*node=1 ' <<<"$services" && grep -Eq '^service=0xe4 .*node=1 ' <<<"$services"; then break; fi
    sleep 1
done
[[ $count == 10 ]]
grep -Eq '^service=0xe .*node=1 ' <<<"$services"
grep -Eq '^service=0x34 .*node=1 ' <<<"$services"
grep -Eq '^service=0xe4 .*node=1 ' <<<"$services"
for unit in "${units[@]}"; do systemctl is-active --quiet "$unit"; done
echo 'QRTR AP prerequisites ready'
modem_start=1
printf 'start\n' >"$state"
echo "After start: $(cat "$state")"
for attempt in {1..55}; do
    if [[ $(cat "$state") != running ]]; then break; fi
    if [[ -d /sys/bus/platform/devices/18800000.wifi/ieee80211 ]] && compgen -G '/sys/class/ieee80211/phy*' >/dev/null; then
        iface=$(iw dev | awk '$1 == "Interface" {print $2; exit}')
        [[ -n "$iface" ]]
        printf 'Wireless PHY registered, interface=%s\n' "$iface"
        if (( sony_online )); then
            touch "$work/sony-ready"
            systemctl start --no-block xperia5-cellular.service
        fi
        systemd-notify --ready --status="Wireless PHY ready on $iface"
        while [[ $(cat "$state") == running && -d "/sys/class/net/$iface" ]]; do
            for unit in "${units[@]}"; do
                if ! systemctl is-active --quiet "$unit"; then
                    printf '%s has stopped unexpectedly\n' "$unit" >&2
                    exit 1
                fi
            done
            sleep 2
        done
        printf 'Wireless hardware became unavailable, modem=%s\n' "$(cat "$state")" >&2
        exit 1
    fi
    sleep 1
done
printf 'Wireless PHY absent; modem=%s\n' "$(cat "$state")"
exit 1
