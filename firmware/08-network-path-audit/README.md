# V0.8.0 断电恢复与网络路径诊断候选（未交付）

源自07-power-weather-recovery；保留用户确认正常的色序、倒180度、主UI与音乐功能。

## 当前问题与门禁
实际断电后Wi-Fi能自动连接，但RTC oscillator_stop置位，时间无效，自动IP和天气均未成功。禁止称修复完成。USB校时只作诊断，不能代替断电后自主恢复验收；演示画面不能作为天气有效证据。

## 本版增量
- 保留07 RTC运行控制/回读、两源HTTP Date备用时间、证书验证。
- USB `wifi_bg_test enabled=true`：仅当前启动临时切802.11b/g，对照11n聚合兼容性；不改密码/NVS，重启恢复默认。`enabled=false`恢复b/g/n。
- `net_probe`增加当前网关和百度原始HTTP收发统计，不保存响应内容；HTTP时间额外记录header返回值。
- UI回归脚本等待真实模式生效，防止异步尚未切换时误采集演示数据。
- `tools/audit_autonomous.py`全程不发USB时间/城市/凭据/演示命令，记录实际自主恢复状态及截图。

## 构建/验证
构建tools/build.ps1，ASCII镜像与产物bee-clock-28-netaudit。
烧录tools/flash_verified.py明确bootloader/partition/app，保留NVS、OTA metadata和全备份。
烧录后立即实际抓屏；网络对照用audit_autonomous.py --bg --seconds 120。
最终验收必须自动Wi-Fi+时间+IP定位+真实天气温湿度通过，持续运行并配合用户物理拔插复测。带电复位不等于断电测试；无卡MP3等既有边界不得冒称已通过。

## 配置工具
工程顶层双击打开时钟配置.cmd；ClockConfig是工具依赖，不删除。不要重复开窗口；串口同时只允许一个操作。

唯一记忆：../../连续开发记忆统一管理/README_总索引.md
当前任务：20261015-配置工具与断电恢复天气修复.md
