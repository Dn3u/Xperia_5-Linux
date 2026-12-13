# Radio 辅助程序

在 Arch Linux ARM AArch64 环境中执行 `make`，需要 C 编译器、`make`、`libqrtr`、`libudev`、`liblzma` 和 `libzstd` 的开发文件。Arch 的 QRTR 开发文件可由 `qrtr-git` 提供。

- `qrtr-all` 和 `pool-watchdog` 分别枚举 QRTR 服务、监护基带内存池初始化。
- `tqftpserv-all` 基于 [tqftpserv](https://github.com/linux-msm/tqftpserv) 的 `eb4b9a0`，增加 QRTR 服务实例选择。保留上游许可证。
- `rmtfs-readback` 基于 [rmtfs](https://github.com/linux-msm/rmtfs) 的 `b30a3eb`，包含共享内存读回检查。保留上游许可证。
- `memshare-pool` 使用设备预留的基带共享内存。
- `observe-sony-services` 在可选 Android radio 运行时不可用时提供回退。该程序确认 modem 日志请求，并向 MiscTA 返回不可用状态。

将生成的六个 AArch64 程序交给 [prepare-radio-overlay.sh](../../tools/prepare-radio-overlay.sh)。准备脚本检查 ELF 架构，对本次编译产物生成校验清单。构建器和链接库版本会影响二进制哈希。固件继续按已验证的参考哈希检查。 [固件与打包说明](../../docs/firmware-and-packages.md)
