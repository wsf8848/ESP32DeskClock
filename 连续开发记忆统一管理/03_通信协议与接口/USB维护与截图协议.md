# USB维护与截图协议

USB Serial/JTAG，COM28，115200，PC先以status做有界就绪握手；切模式与截图保持同一会话。输入为一行UTF8 JSON+LF，不回显输入。

命令：status；mode value=online/offline/live（前两者仅演示，不是真的网络变化）；wifi ssid/password（后台接受，accepted不等于NVS成功/连接成功）；city name/lat/lon/tz（POSIX TZ，中国CST-8）；refresh；snap。

status回真实WiFi IP位，当前mode、视图time/weather_valid、epoch/uptime/heap；V0.2增加ntp_synced，来源NTP回调事件，不抢读sntp_get_sync_status一次性值。

SNAP响应：8字节ASCII BCLK5651，随后LE uint16 width,height，LE uint32 payload_len,crc32，共20字节头；body为原生little-endian RGB565，长度width*height*2。当前320×240=153600 bytes。CRC32与Python zlib一致。

画面来自LVGL flush实际提交SPI前的影子帧，不是电脑模型代画；SPI wire发送前RGB565字节交换。USB以<=1024字节分块写4KB TX环，检查返回；CRC失败/长度不符拒存PNG。SNAP拷贝在LVGL线程完成，发送在console任务，PSRAM缓冲防小栈大局部数组。

密码只进设备clockcfg命名空间的自有配置，不写电脑文件/源码/日志；无全NVS擦除。没有自动GPS/IP定位，城市由用户选。
