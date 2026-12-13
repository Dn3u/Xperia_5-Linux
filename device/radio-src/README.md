# Radio 辅助程序

这里保存与实机载荷核对过的 QRTR 服务枚举工具 `qrtr-all` 和 `pool-watchdog` 源码。

radio 包的载荷检查还需要 `tqftpserv-all`、`observe-sony-services`、`memshare-pool` 和 `rmtfs-readback`。当前发布树缺少这四个辅助程序的配套构建源码，打包 radio 时需从本地工作区准备与部署版本匹配的构建产物。

默认运行配置从只读固件分区读取设备固件。按固件文档准备其他所需输入，设备校准和基带数据由本机提供。 [固件与打包说明](../../docs/firmware-and-packages.md)
