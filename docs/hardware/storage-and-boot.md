# 存储、启动、休眠与散热

## UFS 上游状态与适用范围

主线 Linux 的 SM8150 设备树定义了 UFS 主控 `ufs_mem_hc` 和 PHY `ufs_mem_phy`。Xperia 5（Bahamut）继承 Kumano 公共设备树，其中两者均标为 `status = "disabled"`。直接使用主线设备树启动时，这两个节点默认不会被探测。这里的读写与启动结果来自本项目的设备适配和实测启动配置。 [Bahamut 设备树](https://github.com/torvalds/linux/blob/master/arch/arm64/boot/dts/qcom/sm8150-sony-xperia-kumano-bahamut.dts) · [Kumano 公共设备树](https://github.com/torvalds/linux/blob/master/arch/arm64/boot/dts/qcom/sm8150-sony-xperia-kumano.dtsi)

本项目仅在一台日版 **Xperia 5 SOV41** 上完成 UFS 修复并通过实测。该机的存储器为 **SK hynix H28U72301CMR**，规格 **UFS 2.1**，设备固件版本 **0003**。验证覆盖冷启动识别、指定分区读写与读回校验、运行时挂起恢复，以及从内部 `userdata` 的 Btrfs 根启动 Arch。其他型号的 UFS 未经过测试，同为 Xperia 5 的设备也应先核对实际搭载的存储器型号。

从发布仓库重建内核时，沿用已验收 boot 模板的内置设备树以保持 UFS 启用。使用 #796 的设备树与仓库源码重建的镜像已经在上述 SOV41 上启动到内部 Arch，并通过 Btrfs 文件写入、同步和 SHA-256 读回校验。 [构建方法](../getting-started.md)

在其他设备上验证前，先准备分区备份和可用的回退镜像，从 microSD 启动并优先只读确认 UFS 型号、分区表和重复读取结果。分区定位以该机实际 GPT 标签和容量为准。Android 固件分区继续只读挂载，刷写 Linux 根文件系统前应确认目标确为 `userdata`，并备份其中原有数据。

## 根文件系统

SOV41 的主验证配置把 Arch Linux ARM 放在 UFS 的 userdata 分区，Btrfs 和 ext4 均已验证启动。#799 启用了 `CONFIG_QFMT_V2`，带用户、组和项目配额的 ext4 测试卷已通过读写和离线检查。microSD 也用于移植与运行验证。initramfs 按 microSD、USB、UFS 的顺序检查候选根。默认扫描 microSD 上可用的分区，对 USB 和 UFS 则匹配 GPT 分区名 userdata。显式指定 UUID、PARTUUID 或 PARTLABEL 时仍按传输类型筛选。 [initramfs 源码](../../initramfs/root/init)

实机的 UFS 根分区枚举为 `/dev/sda77`。Linux 也为 USB 大容量存储分配 `/dev/sdX`，枚举次序可能变化，日常配置优先使用经核实的分区标识。固件由使用者自行提取、打包，安装后直接从 Linux 根分区加载。 [固件来源](../firmware-and-packages.md)

## 救援与内核模块

无法找到可启动根时，initramfs 大约 30 秒后进入 BusyBox 救援。也可以在关机时同时按住电源键和音量下，直到看到救援提示再松手。已实测插着电脑线也能用组合键进入救援，正常开机时单按音量下则继续进入 Arch。

USB ACM 枚举后，电脑可访问救援控制台。已集成 Buffyboard 的构建也可在内屏直接输入英文命令。默认使用深色按键和 16×32 控制台字体，键盘在屏幕下方，输出在上方。实机已验证触屏执行 `echo hello`。 [键盘与救援工具的构建方法](../getting-started.md)

救援环境内可短按电源键关机。控制台可用 `reboot` 正常重启、`reboot fastboot` 进入 fastboot、`reboot poweroff` 关机。完整参数见 `reboot --help`。EDL 曾短暂枚举，持续可用性未验收。

#799 在 initramfs 阶段确认本次启动的槽。内置 UFS 可读写、主备 GPT 一致且只有一个活动启动槽时，会写入该槽的启动成功位。进入 BusyBox 救援也算成功。实机停在救援环境时已确认 fastboot 报告 `slot-successful:b: yes`，正常启动也已通过。

#796 已验证内核头文件可构建 AArch64 模块，连续三轮加载和卸载通过。USB 光驱和软驱相关支持有配套模块，具体介质和文件系统需分别验证。配套源码构建应使用同一次构建的 Image、模块和内核头。

## 休眠与温度

当前系统的整机休眠与唤醒经设备使用确认正常。检查休眠时同时核对电源状态和唤醒后的触控、无线及音频。屏幕进入省电状态可单独测试。内核通过 thermal、hwmon 或 IIO 公开 SoC 与板级温度；工具显示的传感器名取决于其识别规则。

```sh
findmnt -n -o SOURCE,FSTYPE,OPTIONS /
lsblk -o NAME,TRAN,FSTYPE,PARTLABEL,MOUNTPOINTS
cat /sys/power/mem_sleep
ls /sys/class/thermal /sys/class/hwmon
```

构建、回退和设备检查顺序见[入门指南](../getting-started.md)。
