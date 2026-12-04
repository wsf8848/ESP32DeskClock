# Changelog

## 0.4.0 — 2026-10-15
- 自动IP城市天气默认开启；手动城市保留备用，HTTPS证书验证开启。
- 当前Wi-Fi一键NVS保存/回读确认，本机配置窗口按钮，无需重输密码。
- 显式USB初始化真实时间并写UTC RTC，来源可观测，不冒称NTP。
- 新IP JSON解析模块与7项测试；既有11项离线回归保持。
- NVS旧settings blob兼容，独立auto_city键。实机通过状态见连续记忆和evidence。
