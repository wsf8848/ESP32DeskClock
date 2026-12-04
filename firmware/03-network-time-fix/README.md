# 桌面小时钟 · ESP32-S3 2.8寸

## 当前状态
采用深空冰蓝UI。资料/示例/板卡规格为240×320，横屏320×240，保留原320×280设计图，不宣称两种尺寸像素相同。第一阶段静态抓屏已通过，第二阶段默认真实模式；网络与城市需配置后实测。

工程正本：C:/Users/Bee/Desktop/桌面小时钟开发/firmware/03-network-time-fix
统一记忆：C:/Users/Bee/Desktop/桌面小时钟开发/连续开发记忆统一管理/README_总索引.md
ASCII构建镜像：D:/Espressif/build_sources/bee-clock-28-netfix（可再生成，不在此编辑源码）
构建输出：D:/Espressif/build/bee-clock-28-netfix

## 编译/测试
```powershell
pwsh -NoProfile -File tools/build.ps1
python tools/test_offline.py
```
构建脚本先同步工作区源码到纯英文临时镜像，使用ESP-IDF5.5.5及LVGL9.6.0，关闭ccache。
生成字体/背景：`python tools/generate_assets.py`。Windows字体栅格仅供个人原型，公开/商业分发前审核字体授权。LVGL保留原LICENSE。

## 静态验收（每次烧录后必做）
先确认VID303A/PID1001、MAC a0:f2:62:e4:a7:cc，备份原Flash与NVS。禁止erase_flash。
```powershell
python tools/device_control.py COM28 capture --mode online --output evidence/device-online.png
python tools/compare_capture.py evidence/host-online.png evidence/device-online.png --output evidence/compare-online.json
python tools/device_control.py COM28 capture --mode offline --output evidence/device-offline.png
python tools/compare_capture.py evidence/host-offline.png evidence/device-offline.png --output evidence/compare-offline.json
```
同一串口会话切模式、等待、抓图；抓图取LVGL实际flush至SPI的影子缓冲，不是电脑生成图；CRC校验失败不接受。截图证明数字渲染路径，物理方向、色序、背光仍需看实体屏幕。

## 真实数据
双击 `配置网络与城市.cmd`，本机弹窗隐藏输入密码、搜索选择实际城市（Open-Meteo地理编码）并通过USB配置，密码不写电脑文件/命令行/日志。只保存于设备自有NVS键。
也可使用CLI：
```powershell
python tools/device_control.py COM28 city --name 深圳 --lat 22.54 --lon 114.06 --tz CST-8
python tools/device_control.py COM28 wifi --ssid YOUR_2_4G_SSID
python tools/device_control.py COM28 mode live
python tools/device_control.py COM28 status
python tools/device_control.py COM28 capture --output evidence/device-live.png
```
深圳坐标仅命令示例，不推定真实位置。Wi-Fi密码由隐藏提示输入或CLOCK_WIFI_PASSWORD环境变量，勿用明文命令参数。
中国时区CST-8，其他时区使用POSIX TZ。没有配置位置时不伪造天气；未校时显示--和未同步；旧天气/更新失败标缓存。天气HTTPS证书验证开启，不做不安全跳过。Open-Meteo数据署名：Weather data by Open-Meteo.com (CC BY 4.0)；发布产品时须在交付资料和适当UI入口保留署名并核对当时API许可。

## 模块
- app_main.c：LVGL/UI任务、DMA flush、抓屏影子缓冲
- board_display.c：SPI3 ST7789T、背光、PCF85063 RTC
- clock_render.c：共享可移植C排版，字体遮罩和动态图标
- clock_model.c：短临界区数据快照、静态/真实模式
- clock_network.c：后台Wi-Fi/NVS/NTP/HTTPS有界重试
- clock_weather.c：天气字段验证
- device_console.c：不回显配置的USB JSON、带长度/CRC抓屏

## 待实测边界
以统一记忆中的最新检查点为准；编译通过不代表烧录、截图、物理屏或真实网络通过。触摸非本次时钟显示需求，未宣称已实现触摸设置。无自动城市定位；由用户选实际城市，避免把IP出口城市误当所在地。

## V0.3.0 网络校时修正候选
实板已选择广州（市中心近似坐标23.1291/113.2644），设备NVS保留既有网络配置，不在工程保存密码。SNTP_MAX_SERVERS=3，30秒首同步重试与DNS/HTTPS诊断。最终完成状态以统一记忆最新CP及真实设备测试为准，不能凭本README认定网络校时已通过。
