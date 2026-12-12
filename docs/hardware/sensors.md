# 传感器与指纹

## 环境与运动传感器

前置光照和加速度为 Plasma 自动亮度及自动旋转提供数据。当前桌面实测功能正常。自动亮度可用强光照射前置感应区域，再移开光源验证亮度回落。旋转可在竖屏和横屏之间做对照。

Qualcomm SSC 保持启用，通过 FastRPC、IIO 和用户态服务向桌面提供所需能力。后置 RGB/IR、气压、陀螺仪及芯片温度有接口或驱动适配。后置色温和绝对照度没有独立仪表校准验收，环境读数与专业计量应分开记录。

```sh
for f in /sys/bus/iio/devices/iio:device*/name; do
    [ ! -r "$f" ] || cat "$f"
done
systemctl status xperia5-sensors.service iio-sensor-proxy.service
```

构建基础用户态包时可选装传感器载荷。省略对应载荷时，服务不会由打包脚本自动启用。查阅[固件和包说明](../firmware-and-packages.md)了解本地输入。

## 指纹

ET580 经 libfprint/fprintd 接入。实机完成录入、正确手指解锁、错误手指拒绝，以及休眠或重启后的复测。指纹依赖设备原有 TEE 固件和与该设备匹配的状态，保留常规密码作为恢复入口。发布内容包含 Linux 侧集成源码和配方。

核对功能时可在 Plasma 的用户设置中录入指纹，再用已录入和未录入的手指对照。若桌面只显示密码，先确认 fprintd 服务和设备是否可见。
