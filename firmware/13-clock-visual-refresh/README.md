# 桌面小时钟 V0.13.0 · 大字时钟与天气卡视觉优化

## 本轮改变
仅重排主屏视觉，功能仍沿用V0.12.0：
- 时分字体84→104px；秒数独立右侧列，保持24小时制与真实秒递增。
- 日期15→20px，星期12→15px，完整年月日更易看。
- 午夜蓝渐变、柔白主字、柔和薄荷青强调，不改变LCD色序/硬件倒180°方向。
- 独立天气卡：天气图标、城市/天气状况在左；46px温度和湿度在右，低/高温放左下。
- 内移音符入口保持中心286,211/44px点击区域；上方Wi-Fi一键配网入口不动。
- 未同步/天气缺失显示占位；缓存有明确标记，负温度/长城市字样有边界控制。

## 保持的功能
历史Wi-Fi自动连接、板AP网页配网（默认密码12345678/192.168.4.1）、自动NTP/RTC与公网IP城市天气；音乐随机/顺序/单曲循环，每次开机50%音量+随机模式、点击才播放；最多256首MP3/4层子目录，只读音乐卡。
网络、天气解析、音乐播放、触摸驱动、显示驱动、原音乐/门户字体、分区和sdkconfig.defaults与12字节级一致，evidence/protected-baseline.json。原音乐5种渲染图字节级一致，evidence/music-render-unchanged.json。

## 构建与验收
- tools/generate_visual_assets.py：生成仅供主屏的独立atlas/背景，不重生原音乐字体。
- tools/build.ps1：ASCII mirror/output bee-clock-28-visual，源码以本目录为唯一正本。
- tools/flash_verified.py：校验板身份和私有原备份，冻结bootloader/partition/app三项，保留Wi-Fi NVS与otadata；不erase_flash。
- tools/test_offline.py + test_music.py：共享C渲染/逻辑回归。
- tools/test_visual_guard.c：210种负温/长城名/未同步/天气缓存/雨雪雷暴/湿度边界的真实C framebuffer保护。
- tools/verify_visual_device.py：真实CRC截图双状态零差异、无PC注入真实时间天气/刷新、秒递增、原音乐入口及默认值回归。

实际验证结果以evidence/visual-device-validation.json及统一记忆为准；编译成功不代表实机通过，数字抓屏不替代物理色彩/触摸。

Windows字体光栅仅个人设备原型使用，商业分发前需审查相应字体许可。
唯一记忆：../../连续开发记忆统一管理/README_总索引.md。
当前任务：20261017-主时钟大字与天气美化.md。
