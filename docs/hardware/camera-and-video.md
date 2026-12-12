# 摄像头与硬件视频

## 摄像头

四颗镜头经 V4L2 Media Controller 和 Qualcomm CAMSS 接入 libcamera，包括后置主摄、超广角、长焦和前摄。实机确认相机可用，主摄和长焦支持自动对焦。图像**尚未经过专业色彩调校**。相机寄存器模式表和颜色参考由用户在本机从原厂数据生成，流程见[固件与软件包](../firmware-and-packages.md)。

| 用途 | 包源码 |
| --- | --- |
| libcamera 管线、自动对焦和 GStreamer 集成 | [xperia5-libcamera](../../packages/arch/xperia5-libcamera) |
| 本地生成镜头寄存器表、颜色参考 | [模式表](../../packages/arch/xperia5-camera-firmware)、[颜色参考](../../packages/arch/xperia5-camera-color) |
| 相机应用和录制 | [xperia5-camera](../../packages/arch/xperia5-camera)、[Kamoso 包](../../packages/arch/xperia5-kamoso) |

使用相机应用时可逐一切换四颗镜头，确认视野与应用选择一致。通过 GStreamer 或 libcamera 独立采集时，应先退出正在占用相机的应用。设备节点顺序会变化，以软件枚举的镜头为准。

## 硬件视频

Qualcomm Iris 通过 V4L2 为应用提供硬件视频。#796 以测试图案运行了 H.264 硬件编码、解析、硬件解码及输出回环。这个结果验证了所用的 H.264 路径，其他编解码配置需单独核对。

```sh
gst-launch-1.0 -q videotestsrc num-buffers=24 \
  ! video/x-raw,format=NV12,width=320,height=240,framerate=30/1 \
  ! v4l2h264enc ! h264parse ! v4l2h264dec ! fakesink sync=false
```
