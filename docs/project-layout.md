# 从哪里找源码

| 想修改的部分 | 入口 |
| --- | --- |
| 启动、根卷搜索、关机充电、救援 | [initramfs 源码](../initramfs)及[存储与启动](hardware/storage-and-boot.md) |
| 固件打包和设备服务 | [packages/arch/xperia5-firmware-local](../packages/arch/xperia5-firmware-local)、[device/radio](../device/radio)和[固件说明](firmware-and-packages.md) |
| Plasma 集成、ALSA UCM、WirePlumber、USB 网络 | [设备配置](../device/files) |
| Arch 包配方、相机、指纹、语音、ADB | [packages/arch](../packages/arch) |
| 显示、USB、UFS、充电、相机和视频的内核驱动 | [内核源码仓库](https://github.com/Dn3u/Xperia_5-Kernel_6.18.64)及[合并补丁](../patches/README.md) |
| 已验证的功能或现场排查 | [硬件状态表](../README.md#硬件状态)和[各硬件分项](hardware) |

主仓库不依赖本机开发目录的绝对路径。内核仓库保留完整源码，主仓库的补丁适用于同一上游基底。另行取得的本地固件、系统镜像、测试镜像、构建文件和原始设备日志不在发布树中。

各硬件文档区分可见的标准接口、实际运行或使用过的功能，以及需要按设备或配件复核的项目。#796 是已有实机验收的基线；由发布源码重新构建的镜像，需要在目标机上重新验收。
