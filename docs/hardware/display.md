# 显示、触控与 GPU

内屏通过 MSM DRM/KMS 提供显示，触控走 Linux 输入接口。Plasma 原生显示设置可使用 HDR、缩放及旋转。关闭内屏时会禁用内屏触控，重新启用内屏后触控恢复。Sony Logo 消失后仍可能短暂出现白色竖线，过去也出现过偶发花屏。

外屏使用 USB-C DisplayPort Alt Mode。四通道模式下，同一台显示器实测 2560×1440、120 Hz，开启 HDR 后可保持出画。这是当前设备和显示器组合的实测上限。外接显示时 USB 数据限 USB 2.0，已使用这台显示器 Hub 上的鼠标验证。直连已经稳定出画。

#796 实机确认 KWin 使用 Mesa Freedreno FD640，Vulkan 枚举到 Turnip Adreno 640。
