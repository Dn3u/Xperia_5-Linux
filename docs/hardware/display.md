# 显示、触控与 GPU

## 内屏

Xperia 5 的 OLED 由 MSM DPU 和 DSI 驱动，通过 DRM/KMS 向桌面公开显示模式和 HDR 能力。KDE Plasma 使用原生显示设置调整方向、缩放、亮度和 HDR。触控通过 Linux 输入子系统提供。接入外屏并在显示设置中关闭内屏时，内屏触控也会禁用；重新启用内屏后触控恢复。

开机时，Sony Logo 消失与 Linux 点亮内屏之间仍可能短暂出现白色竖线。面板接管后的实际显示可单独核对。

## 外屏

当前 SOV41 和测试显示器的实测上限为 **2560×1440、120 Hz、HDR**。USB-C 直连使用四通道 DisplayPort Alt Mode，外接显示时 USB 数据限 **USB 2.0**。同一台显示器已验证画面、DP 音频和 USB 2.0 Hub 上的鼠标。此前出现的首次连接不稳定在最新使用中未再复现。

在 Plasma 中选中外屏后，手动确认分辨率与刷新率。显示器可能默认选 60 Hz。最后用显示器的输入信息页核对实际时序。显示器菜单里的 Hub 模式仅代表菜单设置，外设协商速率可在 Linux 中用 lsusb -t 查看。测试过的 HDMI 扩展坞能出画，其他转接器需按具体型号核对。

## GPU

Adreno 640 的 OpenGL ES 和 Vulkan 由 Mesa Freedreno 与 Turnip 提供。#796 的 KWin 合成器报告 FD640，Vulkan 枚举到 Turnip Adreno 640。系统监视器能否显示利用率取决于监视器和驱动的计数器接口。可以用以下命令检查内核连接器与客户端实际渲染器。

```sh
for p in /sys/class/drm/card*-*/status; do
    printf '%s ' "$p"; cat "$p"
done
vulkaninfo --summary
```

外屏断开时出现 DP 连接器名称属正常，连接状态看 status。测试 DP 音频和充电时分别参考[音频](audio-and-cellular.md)和 [USB 与充电](usb-and-power.md)。
