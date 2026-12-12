#!/usr/bin/env bash
# Assemble an external-module build tree from matching kernel sources and build output.
set -euo pipefail

source_dir=$(realpath -e "${1:?Specify the kernel source directory}")
build_dir=$(realpath -e "${2:?Specify the kernel build directory}")
output_dir=$(realpath -e "${3:?Specify a package source directory}")
package_dir=$(dirname "$(realpath "$0")")
release=$(<"$build_dir/include/config/kernel.release")

if [[ "$release" != 6.18.64-Xperia5 ]]; then
    printf 'Unexpected kernel release: %s\n' "$release" >&2
    exit 1
fi
grep -Fxq 'CONFIG_MODULES=y' "$build_dir/.config"
test -s "$build_dir/Module.symvers"
test ! -e "$output_dir/headers.tar.zst"
test ! -e "$output_dir/PKGBUILD"

stage=$(mktemp -d)
trap 'find "$stage" -depth -delete' EXIT
headers="$stage/headers"
mkdir -p "$headers"
rsync -a --prune-empty-dirs \
    --include='*/' \
    --include='/include/***' --include='/scripts/***' --include='/LICENSES/***' \
    --include='/arch/arm64/include/***' --include='/arch/arm/include/***' \
    --include='/arch/arm64/Makefile*' --include='/kernel/Makefile' \
    --include='/drivers/md/*.h' --include='/net/mac80211/*.h' \
    --include='/drivers/media/i2c/msp3400-driver.h' --include='/drivers/media/usb/dvb-usb/*.h' \
    --include='/drivers/media/dvb-frontends/*.h' --include='/drivers/media/tuners/*.h' \
    --include='/drivers/iio/common/hid-sensors/*.h' \
    --include='Kconfig*' --include='/Makefile' --include='/COPYING' \
    --exclude='*' "$source_dir/" "$headers/"

# This branch's external-module check re-quotes the quoted Kconfig string.
sed -i '/^prepare: CC_VERSION_TEXT :=/,/^PHONY += help/ s/\$(CONFIG_CC_VERSION_TEXT)/$(subst ",,$(CONFIG_CC_VERSION_TEXT))/g' \
    "$headers/Makefile"

if [[ -n ${4:-} ]]; then
    install -m644 "$4" "$headers/include/linux/blkdev.h"
fi

install -m644 "$build_dir/"{.config,Module.symvers,System.map} "$headers/"
install -Dm644 -t "$headers/include/config" "$build_dir/include/config/"{auto.conf,kernel.release}
install -Dm644 -t "$headers/scripts/mod" "$build_dir/scripts/mod/"{elfconfig.h,devicetable-offsets.h}
install -Dm644 "$build_dir/scripts/module.lds" "$headers/scripts/module.lds"
install -Dm644 "$build_dir/arch/arm64/kernel/asm-offsets.s" "$headers/arch/arm64/kernel/asm-offsets.s"
rsync -a --exclude='*.cmd' "$build_dir/include/generated/" "$headers/include/generated/"
rsync -a --exclude='*.cmd' "$build_dir/arch/arm64/include/generated/" "$headers/arch/arm64/include/generated/"

tar --sort=name --owner=0 --group=0 -C "$stage" -cf - headers |
    zstd -q -3 -o "$output_dir/headers.tar.zst"
cp "$package_dir/PKGBUILD" "$output_dir/"
(
    cd "$output_dir"
    printf "sha256sums=('%s')\n" "$(sha256sum headers.tar.zst | cut -d' ' -f1)" >> PKGBUILD
)
