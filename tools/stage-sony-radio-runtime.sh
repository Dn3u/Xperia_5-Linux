#!/bin/bash
# Add a locally sourced Android runtime to a private package build.
set -euo pipefail
source=$(realpath -e -- "${1:?Missing extracted Android runtime}")
target=${2:?Missing package staging directory}
libraries=(ld-android libbase libc++ libc libcgrouprc libcutils libdl libdl_android
           liblog libm libprocessgroup libutils libvndksupport)
install -d -m 0755 "$target/lib"
copy_elf() {
    local input=$1 output=$2 mode=$3
    [[ -f "$input" && ! -L "$input" ]]
    LC_ALL=C readelf -h "$input" | awk '/Machine:/ { valid = $NF == "AArch64" } END { exit !valid }'
    install -m "$mode" "$input" "$output"
}
copy_elf "$source/linker64" "$target/linker64" 0755
for name in "${libraries[@]}"; do
    copy_elf "$source/lib/$name.so" "$target/lib/$name.so" 0644
done
