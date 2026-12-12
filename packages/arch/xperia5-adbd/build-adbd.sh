#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
work=$(mktemp -d)
trap 'find "$work" -depth -delete' EXIT
output=$(realpath -m -- "${1:-$here/adbd}")
git clone --no-checkout https://github.com/happyme531/standalone-linux-adbd.git "$work/source"
repo="$work/source"
git -C "$repo" checkout --detach bdb5cdc4b516b3bc71fd2b805bc36190041a9393
modules=(vendor/{adb,core,fmtlib,libbase,logging} vendor/third_party/{brotli,lz4,zstd})
git -C "$repo" submodule update --init --depth 1 "${modules[@]}"
git -C "$repo" apply "$here/standalone-auth.patch"
for part in adb core libbase logging; do
    git -C "$repo/vendor/$part" apply "$here/patches/$part.patch"
done
crypto=${X5_ADBD_LIBCRYPTO:-$(cc -print-file-name=libcrypto.so)}
test -f "$crypto"
args=()
if [[ -n ${CMAKE_TOOLCHAIN_FILE:-} ]]; then
    args+=("-DCMAKE_TOOLCHAIN_FILE=$CMAKE_TOOLCHAIN_FILE")
fi
cmake -S "$repo" -B "$work/out" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DANDROID_TOOLS_PATCH_VENDOR=OFF -DANDROID_TOOLS_USE_BUNDLED_FMT=ON \
    -DANDROID_TOOLS_BUILD_ADBD_ONLY=ON -DANDROID_TOOLS_ADBD_FULLY_STATIC=OFF \
    -DANDROID_TOOLS_ADBD_USB=ON "-DX5_ADBD_LIBCRYPTO=$crypto" "${args[@]}"
cmake --build "$work/out" --target adbd -j "${X5_BUILD_JOBS:-14}"
install -m 0755 "$work/out/vendor/adbd" "$output"
