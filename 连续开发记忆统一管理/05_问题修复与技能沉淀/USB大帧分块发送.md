
## CP15 首次实机抓屏失败及证据根因
- 时间：2026-10-15T15:05:27 Asia/Shanghai
- 烧录后status首次无JSON ACK；第二次online模式ACK成功、收到320×240抓屏header，但body仅47/153600字节，工具拒绝保存损坏PNG。
- 实机USB仍COM28，8s被动观察无panic/复位日志；不能因首个ACK超时声称固件未启动。
- 已确认根因：ESP-IDF5.5.5 usb_serial_jtag_write_bytes使用xRingbufferSend一次发送完整size，TX环4KB，而write_all直接提交153600字节必不能入队，3s超时后只剩日志。
- 解决：把每次USB发送上限限制1024字节；新增驱动分块单测；重编烧录后必须重新抓屏，未通过前不接真实数据。
- 同时LCD MADCTL应复用原厂BGR位：90度E8/270度28而非E0/20；数字截图无法验证物理色序，后续需实体观察。
- 边界：首帧真实UI尚未取得完整截图，不宣称通过。

## CP16 USB分块修复编译与单测通过，重烧录进行中
- 时间：2026-10-15T15:06:45 Asia/Shanghai
- build-usb-fix.log编译成功；只读完整16MB备份与门禁仍有效；第二次显式三项烧录正在进行，未动NVS/otadata。
- 从真实device_console.c提取同一write_all函数，模拟4KB环缓冲的1024限长/部分写入/零返回三种情况，153600字节完整一致，阻塞正确拒绝；3项通过，evidence/usb-transfer-tests.log。
- MADCTL原厂BGR位修正为E8/28；具体实屏色彩未由截图证明。
- 下一步：此次烧录结束立刻记录后抓屏、status和像素比对；不可仅凭测试/编译判为实机完成。

## CP22 已验证经验同步Skill并校验
- 时间：2026-10-15T15:15:19 Asia/Shanghai
- 已将USB Serial/JTAG TX环缓冲单次整块限制、1024字节分块和CRC/像素验收经验补入C:/Users/Bee/.codex/skills/esp32-lvgl-ui-development/references/pitfalls.md；只写本次3项单测+实机双状态零差异确认过的结论，未把USB首请求丢失猜测当根因。
- quick_validate.py运行结果Skill is valid!；未修改Skill默认7寸驱动参数。
- 02-live-data首构建仍运行；PC测试工具随后执行，等待真实结果。下一步编译结果、显式三项烧录、每次抓屏回归。
