# Xperia 5 Linux

[中文](README.md)

A native AArch64 Linux port for the first-generation Sony Xperia 5 (Bahamut, Snapdragon 855 / SM8150). The primary test device is the Japanese SOV41 running Arch Linux ARM and KDE Plasma. Hardware integration uses standard Linux interfaces and distribution desktop components.

![Fastfetch screenshot of Xperia 5 running Arch Linux ARM and KDE Plasma](docs/fastfetch.png)

- [Getting started and kernel build (Chinese)](docs/getting-started.md)
- [Repository layout and source index (Chinese)](docs/project-layout.md)
- [Userspace packages and local firmware sources (Chinese)](docs/firmware-and-packages.md)
- [Complete Linux 6.18.64 kernel source](https://github.com/Dn3u/Xperia_5-Kernel_6.18.64)
- [Consolidated kernel patch](patches/README.md)

## Hardware status

✓ Confirmed on hardware, △ working with limitations. Status reflects recent checks and device-owner testing.

| Hardware | Status | Verified behavior and limitations |
| --- | --- | --- |
| [Display, touch and GPU](docs/hardware/display.md) | ✓ | Internal HDR and Adreno 640 acceleration were tested. The external display reached 1440p at 120 Hz with HDR and USB 2.0 data. |
| [USB and charging](docs/hardware/usb-and-power.md) | ✓ | DisplayPort, an HDMI dock and USB PD in normal and offline modes were tested. |
| [Storage, boot and suspend](docs/hardware/storage-and-boot.md) | ✓ | Arch on UFS/Btrfs, microSD, the rescue console and system suspend were tested. The UFS fix was verified only on the SOV41 unit with SK hynix H28U72301CMR storage. |
| [Audio and cellular](docs/hardware/audio-and-cellular.md) | △ | Speakers, headsets, DP audio, calls, SMS and VoLTE have working test cases. |
| [Wireless, positioning and NFC](docs/hardware/wireless.md) | ✓ | Wi-Fi and Bluetooth were tested. GPS acquired satellites and obtained a fix. NFC tag discovery and reading were tested. |
| [Sensors and fingerprint](docs/hardware/sensors.md) | ✓ | Rotation, automatic brightness and fingerprint unlock were tested. |
| [Cameras and video](docs/hardware/camera-and-video.md) | ✓ | The camera app works on the test device. H.264 hardware encode/decode passed a fresh round-trip test. Camera color has not been professionally calibrated. |

[KVM compatibility notes](docs/hardware/virtualization.md)

Project-owned source is licensed under [GPL-2.0-only](LICENSE). Third-party components retain their own licenses and attribution. The vendor binaries used by this port come from the unofficial LineageOS 20 release for Xperia 5 (Bahamut). Prepare them locally. [Firmware preparation guide](docs/firmware-and-packages.md)
