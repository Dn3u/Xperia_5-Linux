# 软件包、固件及本地输入

## 厂商二进制来自哪里

本项目使用的厂商文件以 **Xperia 5（Bahamut）的非官方 LineageOS 20** 为来源。该发布帖也包含 Xperia 1 和其他 LineageOS 版本，请选择 Xperia 5 的 LineageOS 20。使用入门指南前，先确认本机分区布局和文件来源。 [LineageOS 发布帖](https://xdaforums.com/t/rom-unofficial-lineageos-20-21-22-for-xperia-1-5.4630585/) · [入门指南](getting-started.md)

固件在本机提取并构建为 Arch 软件包。#799 的 ACM 和 ADB 两版 boot 均从所选 Linux 根文件系统的 `/usr/lib/xperia5-firmware/kernel` 加载内核固件。Radio、蓝牙、传感器、通话和指纹使用软件包安装的文件，启动时无需挂载 Android 固件分区。厂商二进制和含这些文件的软件包只保存在本机。

## 准备固件软件包

将对应设备分区镜像从匹配的系统包解出，或从自己的设备读取到电脑。把 Android sparse 镜像用 `simg2img` 转为 raw 后，再从镜像只读提取文件。按下表整理到仓库外的目录。目录名 `vendor-b` 用于标识提取后的文件树，构建器不访问手机分区。

| 本地输入 | 需要的内容 |
| --- | --- |
| `modem/image/` | 基带、WLAN、ADSP、SLPI、CDSP 和 VPU。文件名和校验以[映射表](../packages/arch/xperia5-firmware-local/stock-firmware.map)及 [radio 清单](../device/radio/usr/lib/xperia5-radio/payload/SHA256SUMS)为准。 |
| `bluetooth/image/` | 蓝牙控制器补丁和配置。 |
| `vendor-b/firmware/` | GPU、IPA、Egista 指纹可信应用。 |
| `vendor-b/etc/wifi/bdwlan.bin` | 本机型号对应的 WLAN 板级数据。 |
| `vendor-b/etc/acdbdata/` | `Sony_kumano_Global_cal.acdb` 和 `Sony_kumano_Speaker_cal.acdb`，用于生成通话校准表。 |
| `firmware-5.bin` | WCN3990 `hw1.0` 固件，传入未压缩文件。发行版 firmware 包提供相同文件时可直接使用，脚本会检查参考 SHA-256。 |
| 可选 Android radio 运行时 | 另提供 `linker64` 和 `lib/` 中的 AArch64 库。构建时用 `--android-runtime` 指定目录，同时从 `vendor-b/bin/` 和 `vendor-b/lib64/` 读取 Sony 配套库与服务。清单见[构建脚本](../tools/stage-sony-radio-runtime.sh)。 |

```sh
mkdir /path/to/firmware-build
./packages/arch/xperia5-firmware-local/prepare-source.py \
  /path/to/extracted /path/to/firmware-5.bin /path/to/firmware-build
cd /path/to/firmware-build
makepkg
```

用 `pacman -U` 安装生成的 `xperia5-firmware-local`。相机模式表另由 [xperia5-camera-firmware](../packages/arch/xperia5-camera-firmware) 打包，构建时用 `XPERIA5_CAMERA_VENDOR_LIBRARY` 指定提取的 `vendor/lib/libcammw.so`。 [xperia5-camera-color](../packages/arch/xperia5-camera-color) 通过 `XPERIA5_ANDROID_CAMERA_METADATA` 接收本地导出的 Camera2 元数据并生成颜色参考。

## 生成基础设备包

[packages/arch](../packages/arch) 保存 PKGBUILD、补丁和配套源码。[device](../device) 保存硬件配置和服务。先按[构建指南](getting-started.md)生成对应内核的模块暂存目录，再在主仓库运行：

```sh
mkdir -p /path/to/package-sources
./packages/arch/prepare-support.sh /path/to/staged-modules /path/to/package-sources
```

脚本会检查模块版本，接受 modules_install 的 lib/modules 或 usr/lib/modules 布局，生成 xperia5-hardware 和 xperia5-modules 的构建输入。进入输出目录后，在 Arch Linux ARM 环境运行 makepkg，并用 pacman -U 安装生成的包。内核头文件可通过 [xperia5-headers/prepare-source.sh](../packages/arch/xperia5-headers/prepare-source.sh) 从同一构建输出准备。

## 可选 radio 与传感器输入

在 Arch Linux ARM AArch64 构建环境中编译 [radio 辅助程序](../device/radio-src)，再准备 radio 和模块包。两个输出目录须为空。

```sh
make -C device/radio-src OUT=/path/to/radio-helpers
mkdir /path/to/radio-overlay /path/to/package-sources
./tools/prepare-radio-overlay.sh /path/to/radio-helpers /path/to/radio-overlay
./packages/arch/prepare-support.sh /path/to/staged-modules /path/to/package-sources \
  --radio-overlay /path/to/radio-overlay --radio-license "$PWD/LICENSE"
```

进入 `/path/to/package-sources` 后执行 `makepkg`。用 `pacman -U` 安装生成的包和上面准备的固件包。要把传感器运行时装入 `xperia5-hardware`，加 `--sensor-assets` 指向包含刚编译的 `qrtr-all` 和本地准备的 `sensor-rpc.tar.gz` 的目录。该归档提供 Hexagon RPC 程序和与本机匹配的传感器配置。基带的 `modem_fs1`、`modem_fs2`、`modem_fsg` 是设备专属状态，由本机提供并保留在仅 root 可读的 `/var/lib/xperia5-radio`。

部分 `PKGBUILD` 需要先在本地生成构建输入。

| 生成文件 | 生成方式 |
| --- | --- |
| `adbd` | 在目标架构或交叉编译环境运行 [build-adbd.sh](../packages/arch/xperia5-adbd/build-adbd.sh)。 |
| `headers.tar.zst` | 从匹配的内核源码和构建输出运行 [prepare-source.sh](../packages/arch/xperia5-headers/prepare-source.sh)。脚本同时生成带校验值的 `PKGBUILD`。 |
| `ipa.ko` | 用匹配的内核源码和构建目录运行 [build-ipa.sh](../packages/arch/xperia5-ipa-wan/build-ipa.sh)。 |

生成 `adbd` 或 `ipa.ko` 后，按本地输出更新对应 `PKGBUILD` 的校验值，再运行 `makepkg`。

项目自有源码采用 GPL-2.0-only；第三方源码和本地载荷适用各自许可。
