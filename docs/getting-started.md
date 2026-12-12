# 入门与内核构建

本发布面向 Xperia 5 第一代 SOV41，主要验证 Arch Linux ARM 和 KDE Plasma。内核以 #796 实机源码为基线，移除了开发探针，并将板级 DTB 和 initramfs 改为本地构建输入。发布源码的构建验证与 #796 的实机测试是两个层次。

完整内核位于 [独立仓库](https://github.com/Dn3u/Xperia_5-Kernel_6.18.64)。构建说明在其 README 中；本仓库的 [initramfs 源码](../initramfs) 包含启动、关机充电和 BusyBox 救援逻辑。构建 initramfs 需要 AArch64 交叉编译环境、cpio、readelf 和本地构建的静态 AArch64 BusyBox。

```sh
./initramfs/build.sh /path/to/aarch64-static-busybox /path/to/xperia5-initramfs.cpio
```

使用 Arch Linux ARM 包管理器安装设备支持。先准备现有根文件系统、只读固件挂载、匹配内核版本的模块和回退镜像，再制作可启动镜像。Android boot 镜像的查看和封装工具位于 [tools](../tools)，其输入应取自本机已知可用的 boot 模板。SOV41 的 fastboot RAM 启动命令在实测中返回 unknown command。UFS 内部启动、microSD 启动及救援界面的状态见[存储与启动](hardware/storage-and-boot.md)。

启动镜像写入、A/B 槽和 userdata 具有设备相关性。发布仓库的构建过程不会自动对设备分区执行写入。
