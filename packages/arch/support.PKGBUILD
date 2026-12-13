# SPDX-License-Identifier: GPL-2.0-only
pkgbase=xperia5-support
pkgname=(xperia5-hardware xperia5-modules @RADIO_PACKAGE@)
pkgver=6.18.64
pkgrel=798.1
arch=(aarch64)
license=(GPL-2.0-only)
options=(!strip !debug)
source=(hardware.tar.zst modules.tar.zst @RADIO_ARCHIVE@)

package_xperia5-hardware() {
    pkgdesc='Sony Xperia 5 hardware integration for Arch Linux ARM'
    depends=(systemd networkmanager alsa-ucm-conf pipewire-audio pipewire-pulse wireplumber
             python geoclue perl libgudev polkit zram-generator)
    optdepends=('xperia5-firmware-local: hardware firmware prepared from local inputs'
                'iio-sensor-proxy: desktop sensor integration'
                'tuned-ppd: desktop power profiles'
                'xperia5-radio: modem and cellular integration')
    install=xperia5-hardware.install
    mapfile -t backup < <(find hardware/etc -type f -printf 'etc/%P\n' | LC_ALL=C sort)
    cp -a hardware/. "$pkgdir/"
}

package_xperia5-modules() {
    pkgdesc='Loadable modules for the matching Xperia 5 Linux kernel'
    depends=(kmod)
    cp -a modules/. "$pkgdir/"
}

package_xperia5-radio() {
    pkgdesc='Sony Xperia 5 radio integration using locally supplied firmware'
    depends=(bash coreutils gawk systemd iproute2 iw networkmanager wireless-regdb util-linux python libqmi 'xperia5-firmware-local>=796-2' qrtr-git systemd-libs xz zstd)
    optdepends=('modemmanager: cellular networking, calls and SMS')
    cp -a radio/. "$pkgdir/"
    install -Dm644 "$srcdir/radio-payload.LICENSE" "$pkgdir/usr/share/licenses/$pkgname/radio-payload.LICENSE"
    install -Dm644 "$srcdir/radio-rmtfs.LICENSE" "$pkgdir/usr/share/licenses/$pkgname/rmtfs.LICENSE"
    install -Dm644 "$srcdir/radio-tqftpserv.LICENSE" "$pkgdir/usr/share/licenses/$pkgname/tqftpserv.LICENSE"
}
