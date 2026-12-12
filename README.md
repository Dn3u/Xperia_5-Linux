# Xperia 5 Linux

[English](README.en.md)

为初代索尼 Xperia 5 移植主线 Linux 内核。设备代号为 Bahamut，采用 Snapdragon 855／SM8150，运行原生 ARM64 Linux。实机主要使用日版 SOV41、Arch Linux ARM 和 KDE Plasma。硬件通过 Linux 标准接口及设备配置接入桌面。

![Xperia 5 运行 Arch Linux ARM 和 KDE Plasma 的 Fastfetch 截图](docs/fastfetch.png)

- [入门与内核构建](docs/getting-started.md)
- [源码与配置索引](docs/project-layout.md)
- [用户态软件包与固件来源](docs/firmware-and-packages.md)
- [完整 Linux 6.18.64 内核源码](https://github.com/Dn3u/Xperia_5-Kernel_6.18.64)
- [合并后的内核补丁](patches/README.md)

## 硬件状态

✓ 有实机成功记录，△ 可用但有已知限制。以下状态以近期复查和设备使用确认记录为准。

| 硬件 | 状态 | 验证与限制 |
| --- | --- | --- |
| [显示、触控与 GPU](docs/hardware/display.md) | ✓ | 内屏 HDR、Adreno 640 加速已测。外屏最高实测 2K 120 Hz HDR，外接显示时 USB 2.0。 |
| [USB 与充电](docs/hardware/usb-and-power.md) | ✓ | DP 直连、HDMI 扩展坞和开机／关机 PD 已测。 |
| [存储、启动与休眠](docs/hardware/storage-and-boot.md) | ✓ | 已验证从 UFS 上的 Btrfs 和 microSD 启动、救援控制台及整机休眠。UFS 修复仅在配备 SK hynix H28U72301CMR 的 SOV41 上实测。 |
| [音频与蜂窝](docs/hardware/audio-and-cellular.md) | △ | 扬声器、耳机、DP 音频、通话、短信和 VoLTE 已有实测。 |
| [无线、定位和 NFC](docs/hardware/wireless.md) | ✓ | Wi-Fi、蓝牙已实测，GPS 已搜星并定位，NFC 已实测寻卡和读取。 |
| [传感器与指纹](docs/hardware/sensors.md) | ✓ | 自动旋转、自动亮度及指纹解锁已实测。 |
| [摄像头与视频](docs/hardware/camera-and-video.md) | ✓ | 相机可用，H.264 硬件编解码已复测。相机尚未经过专业色彩调校。 |

[KVM 兼容性记录](docs/hardware/virtualization.md)

项目自有源码采用 [GPL-2.0-only](LICENSE)。第三方组件保留各自的许可证和署名。移植使用的厂商二进制来自 Xperia 5（Bahamut）的非官方 LineageOS 20，由使用者在本地准备。[固件准备说明](docs/firmware-and-packages.md)
