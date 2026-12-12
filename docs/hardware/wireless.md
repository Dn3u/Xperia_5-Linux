# Wi-Fi、蓝牙、GNSS 与 NFC

| 功能 | Linux 接口 | 当前证据 |
| --- | --- | --- |
| Wi-Fi | WCN3990、ath10k、NetworkManager | 实机有内置无线关联与连接记录。 |
| 蓝牙 | BlueZ、标准蓝牙音频路径 | 实机有连接和音频使用记录，通话场景需按配件复测。 |
| GNSS | 定位服务、GeoClue | GPS 已在实机搜星并取得定位，曾做窗台、室内及冷启动对照。 |
| NFC | Linux NFC、nfc0、PF_NFC | 已验证控制器注册、寻卡及读取。 |

Wi-Fi 排查先确认无线接口和 NetworkManager 是否在线，再查看固件挂载和 radio 服务。蓝牙排查可分别核对控制器、配对以及音频路由。

## GNSS 定位

设备服务从 Qualcomm LOC 转发 NMEA 到本地套接字，GeoClue 通过该套接字向桌面应用提供定位，应用的定位授权由 GeoClue 管理。复测时可在靠窗或开阔处发起定位请求，记录搜到卫星以及获得位置的时间。室内信号较弱时，首次定位可能更慢。

## NFC 读卡

实机已从 ISO-DEP 模拟卡读取空白 NDEF，该卡声明为只读。MIFARE 类模拟卡也通过了寻卡测试。读取是否需要认证取决于卡型和数据区域。

```sh
nmcli device status
bluetoothctl show
ls /sys/class/nfc
systemctl status xperia5-radio.service xperia5-gnss.socket
```

软件包和固件来源见[本地准备说明](../firmware-and-packages.md)。
