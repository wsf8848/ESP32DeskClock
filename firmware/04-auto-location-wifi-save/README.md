# 桌面时钟 V0.4.0 · 自动IP城市天气与一键保存Wi-Fi

工程正本：本目录。唯一连续记忆：../../连续开发记忆统一管理/README_总索引.md。构建镜像 D:/Espressif/build_sources/bee-clock-28-autocity，仅用于构建，不在镜像改源码。

## 使用
- 双击配置网络与城市.cmd：默认自动IP，不必填城市；提供隐藏密码输入。
- “一键永久保存当前已连接 Wi-Fi”：无需再次输入密码，固件核对当前关联AP后写NVS并回读，只有status.wifi_save_result=0才显示成功。设备断电后自动读回并连接，直至主动覆盖/擦除。永久不等于Flash永不损坏。
- 一键按钮位于本机配置窗口，不增加主时钟页面按钮，不改变已验收布局；尚未实现屏幕触摸设置页。
- 自动定位由板子向 https://ipwho.is/?lang=zh-CN 请求自身出口IP定位，对方能看到设备公网出口IP。无GPS，不上传Wi-Fi密码；可能受运营商出口/VPN影响。每6小时及重连刷新，失败60秒重试；手动城市是备用。
- status.location_source=ip/manual_fallback/manual；自动成功不把城市写成手动基线。手动更改：city命令，再location_auto --enabled no；自动重开location_auto --enabled yes。
- 天气HTTPS来自Open-Meteo；保留证书验证、不关闭认证、不使用抓包返回作为实机证据。天气数据署名Open-Meteo.com，公开商用请核对服务许可与署名要求。

## 时间
NTP仍自动重试。此前实板UDP长期超时，因此本机配置会明确使用USB电脑实时时间初始化并写RTC。status.time_source为usb/rtc/ntp/unsynchronized，不把USB或RTC伪称NTP成功。RTC统一保存UTC，IP时区仅影响显示；IP接口当前UTC偏移每6小时刷新，不声称完整离线DST时区库。

## 命令
```powershell
python tools/device_control.py COM28 time_usb
python tools/device_control.py COM28 location_auto --enabled yes
python tools/device_control.py COM28 wifi_save
python tools/device_control.py COM28 status
python tools/validate_auto_features.py COM28 --initialize
pwsh -NoProfile -File tools/build.ps1
python tools/test_location.py
python tools/test_offline.py
```

## 验证边界
当前完整真实功能状态以唯一记忆最新检查点与evidence实际报告为准，不因本README存在判定通过。原UI图320×280，资料屏横放320×240已做适配；软件截图不可证明实体色序/方向，主UI不增加设置按钮。

## 链路兼容性检查
HTTPS明确IPv4，仍进行完整证书校验。当前桌面USB供电默认禁用Wi-Fi站点省电，用于AP兼容性验证，功耗可能高于省电模式；不声称UDP超时已解决。`tools/check_network_path.py`只探设备自身网关和公共服务端口，不扫描局域网其他设备。烧录工具冻结输入，避免构建过程改写传输中的文件。
