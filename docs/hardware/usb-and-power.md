# USB-C、外屏音频与供电

## 数据与外屏

USB-C 支持设备和主机角色。实测范围包括 USB DAC、USB 存储、ADB 和电脑共享网络。ADB 通过配套 adbd 包提供，启用本地主机公钥后已验证推送及拉回 16 MiB 文件并核对内容。USB 网络由 NetworkManager 管理，可在电脑端用连接共享提供路由。ADB 与 USB 网络是独立功能，可分别验收。

四通道 DP 的当前组合达到 1440p 120 Hz HDR，外接显示时 USB 数据限 USB 2.0。USB-C 直连和测试用 HDMI 扩展坞均能出画，近期未再复现首次连接不稳定。扩展坞和直连分别记录，确认传输速率时使用 lsusb -t。DP 音频设备应在外屏接入后出现，详情见[音频](audio-and-cellular.md)。

## 开机与关机充电

电池和充电器数据由 Linux power_supply 接口提供。PMIC 驱动控制输入限流、温度保护和电池侧充电策略。标准双 USB-C PD 墙充直连，在 Arch 运行时和关机充电界面均完成 **9 V／2 A 协商**。关机测试的内核记录显示，进入充电模式约 1 秒后达成协商，长按进入 Arch 之前已经完成。

| 项目 | 如何理解 |
| --- | --- |
| PD 合同 | 9 V／2 A 是供电合同，代表可用上限。 |
| 实际 USB 输入 | 由电池电量、温度、充电阶段及系统负载决定，可同时用功率计核对。 |
| 电池侧电流 | 属于电池端测量，通常和 USB 输入电流不同。 |
| 关机峰值功率 | 本轮验收只确认了 PD 合同，未用功率计验证持续 18 W。 |

关机充电界面支持短按唤亮和长按进入 Arch。拔线后的状态灯和超时行为由 initramfs 管理。接电脑数据线与接 PD 墙充的早期行为可能不同，关机插电脑线曾进入 Sony 绿灯刷机模式。

## 快速检查

```sh
lsusb -t
adb devices
grep -E 'POWER_SUPPLY_(STATUS|ONLINE|VOLTAGE_NOW|CURRENT_NOW|CURRENT_MAX)=' /sys/class/power_supply/*/uevent
```

测试前记录线材、充电器型号及电量。要验证关机模式的 PD 合同，长按启动 Arch 后可用同一次启动的内核日志对照关机充电阶段。
