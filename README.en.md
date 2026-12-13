# Xperia 5 Linux

[中文](README.md)

A native AArch64 Linux port for the first-generation Sony Xperia 5 (Bahamut, Snapdragon 855 / SM8150). The primary test device is the Japanese SOV41 running Arch Linux ARM and KDE Plasma. Hardware integration uses standard Linux interfaces and distribution desktop components.

![Fastfetch screenshot of Xperia 5 running Arch Linux ARM and KDE Plasma](docs/fastfetch.png)

- [Getting started and kernel build (Chinese)](docs/getting-started.md)
- [#799 boot images and checksums](https://github.com/Dn3u/Xperia_5-Linux/releases/tag/xperia5-linux-boot-799)
- [Repository layout and source index (Chinese)](docs/project-layout.md)
- [Userspace packages and local firmware sources (Chinese)](docs/firmware-and-packages.md)
- [Complete Linux 6.18.64 kernel source](https://github.com/Dn3u/Xperia_5-Kernel_6.18.64)
- [Consolidated kernel patch](patches/README.md)

## Repository layout

| Directory | Purpose |
| --- | --- |
| [`docs/`](docs) | Setup and build guides, firmware preparation, and hardware test status. |
| [`patches/`](patches) | Patches for upstream source trees, including the consolidated Linux 6.18.64 patch and the [FFmpeg 9.1 patches](patches/ffmpeg-9.1). Apply the two FFmpeg patches in order for V4L2 P010 output and HDR10 static metadata propagation. |
| [`packages/arch/`](packages/arch) | Arch Linux ARM packaging sources, including `PKGBUILD` recipes, configuration, scripts, and package-specific patches. Build a package with `makepkg` and install it with `pacman -U`. |
| [`device/`](device) | Xperia 5 userspace configuration and integration sources for audio, Bluetooth, the modem, and GNSS. |
| [`initramfs/`](initramfs) | Source for early boot, root filesystem discovery, offline charging, and the rescue console. |
| [`tools/`](tools) | Tools for building and inspecting boot images and for preparing and verifying modem runtime files. |

## Hardware status

✓ Confirmed on hardware, △ working with limitations. Status reflects recent checks and device-owner testing.

| Hardware | Status | Verified behavior and limitations |
| --- | --- | --- |
| [Display, touch and GPU](docs/hardware/display.md) | ✓ | Internal HDR and Adreno 640 acceleration were tested. The external display reached 1440p at 120 Hz with HDR and USB 2.0 data. |
| [USB and charging](docs/hardware/usb-and-power.md) | ✓ | DisplayPort, an HDMI dock and USB PD in normal and offline modes were tested. |
| [Storage, boot and suspend](docs/hardware/storage-and-boot.md) | ✓ | Arch on UFS with ext4 or Btrfs, microSD boot, the rescue console, boot-slot confirmation and system suspend were tested. The UFS fix was verified only on the SOV41 unit with SK hynix H28U72301CMR storage. |
| [Audio and cellular](docs/hardware/audio-and-cellular.md) | △ | Speakers, headsets, DP audio, calls, SMS and VoLTE have working test cases. |
| [Wireless, positioning and NFC](docs/hardware/wireless.md) | ✓ | Wi-Fi and Bluetooth were tested. GPS acquired satellites and obtained a fix. NFC tag discovery and reading were tested. |
| [Sensors and fingerprint](docs/hardware/sensors.md) | ✓ | Rotation, automatic brightness and fingerprint unlock were tested. |
| [Cameras and video](docs/hardware/camera-and-video.md) | ✓ | The camera app works on the test device. H.264 hardware encode/decode passed a fresh round-trip test. Camera color has not been professionally calibrated. |

[KVM compatibility notes](docs/hardware/virtualization.md)

Project-owned source is licensed under [GPL-2.0-only](LICENSE). Third-party components retain their own licenses and attribution. Extract the required firmware from the matching unofficial LineageOS 20 release for Xperia 5 (Bahamut) or from the device, then build the firmware packages locally. The installed system reads firmware from its root filesystem without mounting the Android firmware partitions. [Firmware preparation guide](docs/firmware-and-packages.md)
