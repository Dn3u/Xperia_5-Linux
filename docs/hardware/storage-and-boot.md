# 存储、启动、休眠与散热

## 根文件系统

SOV41 的主验证配置把 Arch Linux ARM 放在 UFS 的 userdata 分区，使用 Btrfs。microSD 也用于移植与运行验证。initramfs 按 microSD、USB、UFS 的顺序检查候选根。默认扫描 microSD 上可用的分区，对 USB 和 UFS 则匹配 GPT 分区名 userdata。显式指定 UUID、PARTUUID 或 PARTLABEL 时仍按传输类型筛选。识别条件和顺序以 [initramfs 源码](../../initramfs/root/init)为准。

#796 的 UFS 根分区实测枚举为 /dev/sda77。Linux 也为 USB 大容量存储分配 /dev/sdX，枚举次序可能变化，日常配置优先使用经核实的分区标识。UFS 固件分区按需只读挂载，参见[固件来源](../firmware-and-packages.md)。

## 救援与内核模块

无法找到可启动根时，initramfs 大约 30 秒后进入 BusyBox 救援。USB ACM 可用时，电脑能访问救援控制台；若没有枚举，可用屏幕来区分救援、充电界面和早期启动故障。救援环境可正常重启、进入 fastboot 和关机。EDL 曾短暂枚举，持续可用性未验收。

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
