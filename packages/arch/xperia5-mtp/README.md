# Xperia 5 USB 文件传输

用于 Xperia 5 的 Arch Linux ARM 用户态包。构建时会下载并校验 uMTP-Responder 1.8.1。

```sh
makepkg -s
sudo pacman -U ./xperia5-mtp-1.8.1-9-aarch64.pkg.tar.xz
```

在 Plasma 中打开「USB 文件传输」，选择文件夹后开启 MTP。默认路径是 `xperia` 用户的 XDG 下载目录。电脑端从 `Xperia 5 → Shared files` 访问所选目录。

MTP 复用内核现有的 USB FunctionFS。切换模式时 USB 会短暂重新枚举。USB 网卡可以和 MTP 同时使用，已启用的 ADB 服务会在关闭 MTP 后恢复。

项目的界面和设备集成文件沿用仓库的 GPL-2.0-only。uMTP-Responder 及其补丁采用上游的 GPL-3.0-or-later。两者在包中作为独立程序运行。
