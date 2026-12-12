# 摄像头与硬件视频

四颗镜头通过 V4L2 Media Controller 和 Qualcomm CAMSS 接入 libcamera。主摄和长焦支持自动对焦，当前相机应用已由实机使用确认可用。相机尚未经过专业色彩调校，模式表和颜色参考在本地从原厂数据生成。

Qualcomm Iris 通过 V4L2 提供硬件视频。本轮在 #796 上复测 H.264 硬件编码和解码回环通过。
