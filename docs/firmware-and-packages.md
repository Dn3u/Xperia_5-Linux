# 软件包、固件及本地输入

## 厂商二进制来自哪里

本项目使用的厂商二进制以 **Xperia 5（Bahamut）的非官方 LineageOS 20** 为来源。获取入口见 [XDA 的 Xperia 1 / 5 LineageOS 发布帖](https://xdaforums.com/t/rom-unofficial-lineageos-20-21-22-for-xperia-1-5.4630585/)。该帖也包含 Xperia 1 和其他 LineageOS 版本，请选择 Xperia 5 的 LineageOS 20。使用[入门指南](getting-started.md)前，先确认本机分区布局和文件来源。仓库提供适配源码与校验信息，厂商二进制由使用者在本地自己准备。

#799 的 ADB 和 ACM 启动镜像都从已安装的本地固件包加载内核固件。当前实机用 `xperia5-firmware-local` 提供 `/usr/lib/xperia5-firmware/kernel`，运行时无需挂载 Android 固件分区。固件包应由使用者从匹配机型的资料中提取并在本地构建。

| 本地输入 | 用途 | 位置与准备方法 |
| --- | --- | --- |
| modem_b、bluetooth_b、vendor_b 中匹配的厂商文件 | 基带、蓝牙、DSP、VPU、GPU 签名载荷和指纹 TEE | 本地准备固件时使用。[旧版挂载配置](../device/radio/usr/lib/systemd/system)记录了历史配置的分区名与文件系统类型。[#796 固件映射清单](https://github.com/Dn3u/Xperia_5-Linux/blob/xperia5-linux-boot-796/initramfs/root/etc/xperia5-stock-firmware)记录了原始文件名与校验值。 |
| 本地 libcammw.so | 相机模式表 | 从对应 vendor 取出，由 [xperia5-camera-firmware](../packages/arch/xperia5-camera-firmware) 在本地生成。可用 XPERIA5_CAMERA_VENDOR_LIBRARY 指向取出的文件。 |
| Android Camera2 元数据导出 | 相机颜色参考 | 由 [xperia5-camera-color](../packages/arch/xperia5-camera-color) 本地处理，使用 XPERIA5_ANDROID_CAMERA_METADATA 指定输入。 |
| Android 动态链接器和运行库 | 可选 radio 兼容运行时 | [暂存脚本](../tools/stage-sony-radio-runtime.sh)接受已提取的 Android AArch64 运行时目录。文件清单以脚本为准。 |
| 本机的基带状态和校准 | 每机基带配置 | 单独保留在本机，不能作为通用固件复制到别的设备。 |

从公开下载的系统包和设备本机分区提取时，保存原始包版本、设备型号及文件 SHA-256 到本地备查。GPU 桌面渲染使用发行版 Mesa，有适用上游文件时可以使用 linux-firmware，设备签名载荷仍需匹配本机配置。

## 生成基础设备包

[packages/arch](../packages/arch) 保存 PKGBUILD、补丁和配套源码。[device](../device) 保存硬件配置和服务。先按[构建指南](getting-started.md)生成对应内核的模块暂存目录，再在主仓库运行：

```sh
mkdir -p /path/to/package-sources
./packages/arch/prepare-support.sh /path/to/staged-modules /path/to/package-sources
```

脚本会检查模块版本，接受 modules_install 的 lib/modules 或 usr/lib/modules 布局，生成 xperia5-hardware 和 xperia5-modules 的构建输入。进入输出目录后，在 Arch Linux ARM 环境运行 makepkg，并用 pacman -U 安装生成的包。内核头文件可通过 [xperia5-headers/prepare-source.sh](../packages/arch/xperia5-headers/prepare-source.sh) 从同一构建输出准备。

## 可选 radio 与传感器输入

已有与测试版本匹配的 radio 载荷时，可以将 [device/radio](../device/radio) 复制到本地暂存目录，把自备载荷放入 usr/lib/xperia5-radio/payload。清单由同目录的 SHA256SUMS 描述。准备目录时保留二进制的执行权限及来源许可，验证脚本会检查路径、校验值和不应打包的设备状态。

```sh
bash tools/verify-radio-payload.sh /path/to/local-radio-overlay
./packages/arch/prepare-support.sh /path/to/staged-modules /path/to/empty-output \
  --radio-overlay /path/to/local-radio-overlay \
  --radio-license /path/to/local-radio-license
```

需要按实机配置启用传感器时，再加 --sensor-assets 指向含 AArch64 qrtr-all 和 sensor-rpc.tar.gz 的本地目录。该运行时归档应包含与部署匹配的 Hexagon RPC 和传感器配置。基础包可以独立生成，完整无线和传感器集成依赖上述本地载荷。当前仓库尚不能仅凭两份克隆重建全部 radio、传感器及厂商运行时。

本地构建 adbd 时运行 [build-adbd.sh](../packages/arch/xperia5-adbd/build-adbd.sh)。可选蜂窝 WAN 模块的 [build-ipa.sh](../packages/arch/xperia5-ipa-wan/build-ipa.sh) 接受内核源码树和构建目录。按本地输出更新对应二进制输入的 PKGBUILD 校验值，再用 makepkg 构建。

项目自有源码采用 GPL-2.0-only；第三方源码和本地载荷适用各自许可。
