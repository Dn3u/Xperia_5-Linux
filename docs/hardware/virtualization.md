# Xperia 5 SOV41 的 KVM 验证

Sony Xperia 5 SOV41（Bahamut，SM8150）使用 KDDI 55.2.C.3.21-R9C 的早期引导固件。实机从 EL1 进入 Linux。临时加入 KVM 的 #797 冷启动后，内核报告 `HYP mode not available`，未注册 `/dev/kvm`。

| 验证路径 | 结果 |
| --- | --- |
| 原厂 A、B 槽 | 两槽的 ABL、XBL、XBL_CONFIG、HYP、TZ 和 DEVCFG 都与商业版原厂包对应镜像匹配。没有通过切换槽位得到不同的早期引导链。 |
| 原厂商业版、预商用版和开发／测试版 | 上述镜像的入口点、段布局和可加载内容一致。包级签名和运行时策略仍可能不同，现有证据未显示支持 EL2 交接的配置。 |
| 本地 LineageOS 20 | 更新清单只有 boot、dtbo、system、vbmeta、vendor，沿用现有早期引导固件。 |
| fastboot RAM 启动 | 原厂 fastboot 收到 #797 镜像，执行启动时返回 `unknown command`。 |
| #797 B 槽冷启动 | `CONFIG_VIRTUALIZATION=y` 与 `CONFIG_KVM=y`，Arch 从 UFS 启动，CPU 仍从 EL1 进入。来宾测试因缺少 `/dev/kvm` 未执行。 |

验收需要在同一次实机启动中确认内核从 EL2 进入、`/dev/kvm` 可打开，并由来宾执行指令产生预期的 MMIO 写入。目前缺少针对 SOV41 原厂启动链、能够将 EL2 交给 Linux 的兼容引导固件或受支持的交接接口。

#796 已刷回 B 槽，启动后读回校验通过。Arch 根文件系统仍位于 UFS 的 `/dev/sda77`，文件系统为 Btrfs。

