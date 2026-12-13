#!/bin/bash
# Stage the packaged Sony AP helpers in RAM.
set -euo pipefail
umask 077
assets=/usr/lib/xperia5-firmware/android-runtime
vendor=/usr/lib/xperia5-firmware/sony
stage=${1:?Missing radio runtime directory}
[[ $(stat -f -c %T -- "${stage%/*}") == tmpfs ]]
install -d -m 0700 "$stage/bin" "$stage/lib"
install -m 0700 "$assets/linker64" "$stage/"
for name in tad sct_service ta_qmi_service mlog_qmi_service; do
    install -m 0700 "$vendor/bin/$name" "$stage/bin/"
done
for library in "$assets"/lib/*.so; do
    name=${library##*/}
    if [[ -r "$vendor/lib/$name" ]]; then
        library="$vendor/lib/$name"
    fi
    install -m 0600 "$library" "$stage/lib/"
done
for name in libmiscta libqmi_common_so libqmi_csi libqmi_encdec libta; do
    install -m 0600 "$vendor/lib/$name.so" "$stage/lib/"
done
mapfile -t ta < <(lsblk -bnrpo NAME,PARTLABEL,LOG-SEC,SIZE | awk 'tolower($2)=="ta" && $3==4096 && $4==8388608 { print $1 }')
[[ ${#ta[@]} == 1 && ${ta[0]} =~ ^/dev/sd[a-z]+[0-9]+$ ]]
dd if="${ta[0]}" of="$stage/ta-copy" bs=1048576 count=8 iflag=fullblock status=none
[[ $(stat -c %s "$stage/ta-copy") == 8388608 ]]
losetup --find --show --sector-size 4096 -- "$stage/ta-copy"
