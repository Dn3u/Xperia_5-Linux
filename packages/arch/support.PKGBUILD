pkgbase=xperia5-support
pkgname=(xperia5-hardware xperia5-radio xperia5-modules-@BUILD_NUMBER@)
pkgver=6.18.64.@BUILD_NUMBER@
pkgrel=29
arch=(aarch64)
license=('LicenseRef-Xperia5-local-device-files')
options=(!strip !debug)
source=(hardware.tar.zst radio.tar.zst modules.tar.zst)

package_xperia5-hardware() {
    pkgdesc='Sony Xperia 5 hardware integration for Arch Linux ARM'
    depends=(systemd networkmanager iio-sensor-proxy alsa-ucm-conf pipewire-audio
             pipewire-pulse wireplumber python geoclue perl libgudev polkit
             protobuf-c libqmi libqrtr-glib tuned-ppd zram-generator)
    optdepends=('bluez: Bluetooth services' 'bluez-obex: Bluetooth file transfer')
    install=xperia5-hardware.install
    mapfile -t backup < <(find hardware/etc -type f -printf 'etc/%P\n' | LC_ALL=C sort)
    cp -a hardware/. "$pkgdir/"
}

package_xperia5-radio() {
    pkgdesc='Sony Xperia 5 radio services using UFS firmware'
    depends=(bash coreutils systemd iproute2 iw networkmanager wireless-regdb util-linux python libqmi)
    optdepends=('modemmanager: cellular networking, calls and SMS')
    cp -a radio/. "$pkgdir/"
}

package_xperia5-modules-@BUILD_NUMBER@() {
    pkgdesc='Loadable modules for the Xperia 5 Linux 6.18.64 #@BUILD_NUMBER@ boot image'
    depends=(kmod)
    cp -a modules/. "$pkgdir/"
}
