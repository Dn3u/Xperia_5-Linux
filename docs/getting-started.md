# 从源码构建与启动

## 适用范围

主验证设备为 Xperia 5 第一代 SOV41（Bahamut，SM8150），运行 Arch Linux ARM 和 KDE Plasma。Linux 6.18.64 源码来自独立内核仓库。#799 在 #796 实机基线的基础上补齐 ext4 配额配置，并在 initramfs 内确认启动槽。下列步骤覆盖本地构建和已有 Linux boot 模板的更新。若设备还没有经过验证的 Linux 启动环境，应先准备该机对应的原厂恢复方案。 [内核源码](https://github.com/Dn3u/Xperia_5-Kernel_6.18.64)

## 1. 准备输入

- 两个仓库的源码，同一套 AArch64 交叉编译工具链，以及 make、cpio、readelf、Python 3、zstd、modinfo 和 depmod。
- 自行构建的静态 AArch64 BusyBox，包含 initramfs 脚本使用的 mount、blkid、getty、switch_root 等组件。
- 已经在同一台手机上启动过的 64 MiB Linux boot 镜像及事先保存的 SHA-256。原厂 Android boot 与带 AVB 尾部的镜像需要分别处理。
- 能运行 AArch64 Linux 的根目录，包含可执行的 /sbin/init。当前验证的是 Arch Linux ARM，可以先在 microSD 上准备 ext4 或 Btrfs 根再测试。现有 UFS 中的数据和固件分区保持原样。
- 可按需要准备本地 LineageOS 20 厂商文件和标准发行版软件包。见[软件包和固件](firmware-and-packages.md)。
- 如需在旧 boot 模板上应用内屏启动修复，安装设备树工具包提供的 `fdtput`。

## 2. 构建 initramfs、DTB、内核和模块

在主仓库中生成 initramfs，并从已在同一台手机上验证过的 Linux boot 模板提取内置的 Bahamut DTB。使用事先保存的模板 SHA-256。用于内部 UFS 启动的模板需要已实际从 UFS 启动。

```sh
./initramfs/build.sh /path/to/static-aarch64-busybox \
  /path/to/xperia5-initramfs.cpio adb-local-firmware
python3 tools/replace-linux-kernel.py \
  --template /path/to/verified-linux-boot.img \
  --template-sha256 <recorded-sha256> \
  --extract-board-dtb --panel-reset-hold \
  --output /path/to/xperia5-board.dtb
```

`adb-local-firmware` 对应 #799 的 ADB 配置，构建另需 `patch`。省略第三个参数或传入 `acm` 会构建正常启动时提供 USB ACM 串口的配置。两个启动版本均从所选 Linux 根文件系统读取本地打包的固件。原来按 ADB 配置的 Arch 若需要串口登录，请停用 `xperia5-adbd.service`，解除 `serial-getty@ttyGS0.service` 的屏蔽并启用它。 [固件准备说明](firmware-and-packages.md)

要启用救援触屏键盘，在临时的 AArch64 Alpine 根目录中配置对应的 postmarketOS、Alpine 软件源和签名密钥，然后安装 `buffyboard`、`eudev` 和 `font-terminus`。实测使用了 Buffyboard 3.6.0。把这个根目录传给构建脚本的第五个参数，脚本会收集 Buffyboard、输入设备识别所需的 udev 组件、musl 依赖和 16×32 的控制台字体。以上组件均从本地准备的软件包根目录读取。 [Buffyboard 软件包](https://pkgs.postmarketos.org/package/main/postmarketos/aarch64/buffyboard)

```sh
./initramfs/build.sh /path/to/static-aarch64-busybox \
  /path/to/xperia5-initramfs.cpio adb-local-firmware "" /path/to/alpine-aarch64-root
```

救援工具目录可作为第四个参数传入。该目录包含 `rescue/bin/`、`usr/lib/`（包括工具所用的 AArch64 glibc 加载器和共享库）及 `etc/mke2fs.conf`。这些工具应从同一套 AArch64 发行版软件包准备，并在本地构建时加入 initramfs。

对于已验收且使用低电平有效 GPIO6 的 SOV41，`--panel-reset-hold` 会在提取出的 DTB 上加入启动时的 OLED 复位状态。模板已包含正确的复位状态时，在提取和打包命令中都可省略该选项。

在内核仓库使用新的 `out` 目录执行以下命令。内核会把该 DTB 嵌入 Image，保留已验收的 UFS 主控、PHY 和供电配置。直接用内核源码树生成的 Bahamut DTB 会沿用禁用的 UFS 节点。设置空的 LOCALVERSION 可避免在无标签的 Git 工作树中附加加号，保持模块版本为 6.18.64-Xperia5。

```sh
export ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- LOCALVERSION=
make O=out xperia5_defconfig
scripts/config --file out/.config --set-str INITRAMFS_SOURCE /path/to/xperia5-initramfs.cpio
make O=out olddefconfig
install -D -m 0644 /path/to/xperia5-board.dtb \
  out/arch/arm64/boot/dts/qcom/sm8150-sony-xperia-kumano-bahamut.dtb
make O=out -j14 Image modules
make -s O=out kernelrelease
make O=out INSTALL_MOD_PATH=/path/to/staged-modules INSTALL_MOD_STRIP=1 modules_install
```

预期内核版本为 6.18.64-Xperia5。启动镜像、模块以及[内核头](../packages/arch/xperia5-headers)应来自同一构建。生成包的步骤见[软件包和固件](firmware-and-packages.md)。

## 3. 制作本地 boot 镜像

返回主仓库，用同一模板制作镜像。如果提取时用了 `--panel-reset-hold`，打包时也加上该选项，让工具核对内置设备树只增加了对应的复位状态。工具保留模板的 ramdisk、命令行、外部 DTB 和其他启动头信息。早期用户态本身已通过上一步嵌入新内核。

```sh
python3 tools/replace-linux-kernel.py \
  --template /path/to/verified-linux-boot.img \
  --template-sha256 <recorded-sha256> \
  --panel-reset-hold \
  --image /path/to/kernel/out/arch/arm64/boot/Image \
  --output /path/to/xperia5-linux-boot.img
```

产物是本地文件。需由经过核对的 fastboot 流程选择 Linux 槽并执行写入。先核对机型、槽位、目标分区和回退镜像，写入另一个槽或把整盘镜像写入内部 userdata 都可能改变原有系统。SOV41 原厂 fastboot 曾拒绝 RAM 启动命令，应在确认回退路径后才做冷启动测试。本文没有给出可通用于不同槽布局的刷写命令。

## 4. 验证启动与恢复

启动后检查以下结果，再进入各硬件分项。

```sh
uname -r
findmnt -n -o SOURCE,FSTYPE /
lsblk -o NAME,TRAN,FSTYPE,PARTLABEL,MOUNTPOINTS
systemctl --failed
```

UFS 的 Linux 根用 userdata 分区标签识别；microSD 和 USB 的查找次序见[启动与存储](hardware/storage-and-boot.md)。约 30 秒未找到根时可进入 BusyBox 救援。准备回退时保留原来能工作的 Linux boot 镜像，用相同设备和明确槽位恢复，并在系统启动后复核根分区、内核版本和所需服务。

[两仓库目录索引](project-layout.md)列出了内核驱动、设备配置与包源码的对应位置。
