# 用户态软件包与固件来源

[packages/arch](../packages/arch) 保存 Arch Linux ARM 的 PKGBUILD、补丁及对应文本源码。[device](../device) 保存硬件集成配置和固件挂载服务。配方的本地输入准备好后，在 AArch64 环境用 makepkg 构建，再用 pacman -U 安装。与内核绑定的 headers、modules 和 IPA 模块应使用同一次构建的产物。

| 用途 | 来源与本地准备 |
| --- | --- |
| 基带、蓝牙、DSP、VPU、指纹 TEE | 使用本人设备的对应 UFS 固件分区，或从自行取得的匹配原厂包中提取。挂载单元位于 device/radio；SOV41 基线使用 vendor_b。用只读方式访问必要分区。 |
| GPU | 使用匹配的 linux-firmware 文件；设备专用签名载荷仍需要从匹配的原厂分区取用。Mesa Freedreno／Turnip 从发行版安装。 |
| 摄像头模式表 | xperia5-camera-firmware 在本地从原厂 vendor 中的 libcammw.so 生成模式表，可用 XPERIA5_CAMERA_VENDOR_LIBRARY 指定文件。 |
| 摄像头颜色参考 | xperia5-camera-color 读取用户本地的 Android Camera2 元数据导出，通过 XPERIA5_ANDROID_CAMERA_METADATA 指定。生成文件留在本地。 |
| Android 运行时 | radio 配置需要时，可用 tools/stage-sony-radio-runtime.sh 将本地已提取的 linker64 及依赖暂存到私有打包目录。 |
| 原厂固件文件名和校验 | initramfs/root/etc/xperia5-stock-firmware 列出经测试版本的文件名、目标路径和校验值。版本差异需要重新核对。 |

adbd、内核头、IPA 模块及整合包需要本地编译产物。历史整合包配方还引用了板级 radio 和传感器载荷，源码树只保留可审查的项目文件。缺少这些输入时，配方不能直接构建完整设备包。各子系统可以按对应配方独立构建。

项目自有源码使用 GPL-2.0-only。配方中的第三方源码和补丁以各自许可证为准。厂商镜像、固件二进制、私有校准转储、用户资料和预编译安装包均在本地管理。

本地构建 adbd 时，在 xperia5-adbd 目录运行 build-adbd.sh。它使用固定上游版本和子模块，并应用 USB 密钥验证相关的发布补丁。可选的蜂窝 WAN 调整位于 xperia5-ipa-wan，build-ipa.sh 接受内核源码树和已完成构建的输出目录。生成本地二进制后，以实际产物更新对应 PKGBUILD 的校验值，再运行 makepkg。
