# 显示修正重要说明

当前06-display-color-rotate来自05音乐版，修正LCD像素端序并按用户要求倒转180度，同时调整触摸坐标。
原B0 RAMCTRL=00 E8为little-endian，而flush又swap，产生线序不匹配。现B0=00 E0为MSB-first，软件RGB565 swap保留；MADCTL=28、SPI20MHz。
软件抓屏取LCD发送前影子帧，仍按逻辑坐标正向显示，不能靠它证明物理LCD色序或方向正确。若实体仍有偏色/花屏，请提供含屏幕与边框方向的照片，勿用软件PNG代替照片。

# 桌面时钟 V0.6.0 · SD MP3音乐播放器

工程正本本目录；唯一记忆../../连续开发记忆统一管理/README_总索引.md，本轮任务20261015-SD音乐播放器与触摸入口.md。

## 操作
1. 时钟右下角齿轮小按钮进入音乐页；左上角返回时钟。
2. 使用FAT格式内存卡，放入MP3文件（根目录或子文件夹，最多4层、256曲），插入板上卡槽。无卡时每10秒尝试读取，也可点音乐页卡片右侧“重读”图标。程序不格式化、不会写入/删除卡内音乐。
3. 点击中央播放：首次随机选曲；播放中点击暂停/恢复。下一首随机且尽量不连续重复，上一首按播放历史回退（最多64条，首次无历史时重新播放当前）。自然播完随机下一首。
4. 下方音量条支持点击与拖动，两侧减/加每次5%，范围0~100，默认25%。
5. 显示MP3文件名（不是未解析的ID3歌曲标题）、状态/曲序/播放经过时间；长曲名播放中逐字滚动。返回时钟不会强制停止播放。
6. 无卡/无MP3/坏文件不假装播放；重新插卡后重读。热拔卡或卡格式不支持可能需重新插入、重读或复位，未声称全部热插拔场景已实测。

## 硬件
- SDMMC1bit CLK14/CMD17/D0=16、D3=21上拉，10MHz。
- PCM5101 I2S1 BCLK48/LRCLK38/DOUT47，16bit stereo；mono解码自动双声道输出，按音源采样率配置。
- 触摸CST3530(0x58)/CST328(0x1A)，I2C1 SDA1/SCL3/RST2，现代驱动避免与RTC I2C0混用旧driver。横屏旋转遵照原厂LVGL8坐标公式。
- 实际出声需连接板上音频输出对应的扬声器/音响；数字I2S写入成功不等于物理听音通过。

## 构建与验收
`pwsh -NoProfile -File tools/build.ps1` → 冻结输入、明确3项保留NVS烧录 `python tools/flash_verified.py --port COM28` → `python tools/validate_music_device.py`。
电脑测试`tools/test_offline.py`11项+`tools/test_music.py`8项，真实通过状态以evidence/报告为准。串口tap_test仅软件注入，不计物理触摸证据；无SD不能报MP3播放完成。

## USB维护JSON
page value=clock/music；music action=play/next/previous/volume/rescan/stop（volume带value0~100）；tap_test x/y为显式软件测试；status.music含卡状态/数量/曲名/音量/paused/playing/decoder帧数/采样率/I2S字节数，status.touch_controller和physical_touch_samples用于区分真实输入。

## 不改变的功能/边界
保留04的自动IP/天气候选与已保存Wi-Fi/RTC；既有HTTPS超时未在此轮宣称修复。主UI仅新增齿轮区域，原320×240适配边界不变。
Helix解码器来自用户原厂本地组件，保留RPSL/RCSL相关LICENSE和源头版权；公开商业分发前审核该组件许可，不将整个工程误称全部MIT。
