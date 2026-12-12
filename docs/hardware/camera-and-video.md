# 摄像头与硬件视频

四颗镜头通过 V4L2 Media Controller 和 Qualcomm CAMSS 接入 libcamera。主摄和长焦支持自动对焦。相机尚未经过专业色彩调校，模式表和颜色参考在本地从原厂数据生成。

Qualcomm Iris 通过 V4L2 提供硬件视频。H.264 硬件编码和解码有实机回环记录。
