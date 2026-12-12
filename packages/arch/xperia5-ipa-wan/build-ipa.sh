#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
source_tree=$(realpath -e -- "${1:?Specify the matching kernel source tree}")
build_tree=$(realpath -e -- "${2:?Specify the matching kernel build directory}")
output=$(realpath -m -- "${3:-$here/ipa.ko}")
work=$(mktemp -d)
trap 'find "$work" -depth -delete' EXIT
cp -a "$source_tree/drivers/net/ipa/." "$work/"
patch -d "$work" --fuzz=0 -p1 < "$here/ipa-wan.patch"
make -C "$build_tree" M="$work" modules
install -m 0644 "$work/ipa.ko" "$output"
