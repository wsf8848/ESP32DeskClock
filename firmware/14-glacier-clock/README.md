# 桌面小时钟 V0.14.0 · 冰川青时分配色

采用用户选中的A配色：小时冰蓝、分钟薄荷青，两组数字均有轻微纵向渐层。
只改变主屏104px时分颜色，秒数/冒号/日期/天气/字体大小/点击区域均沿用13；不加入光晕、不牺牲LCD清晰度。

## 保护范围
原网络/AP网页配网、天气数据、MP3播放器三模式/50%随机默认/256首列表、主屏布局、音乐页、字体资源、显示色序与180°、触摸驱动/分区不变，见evidence/protected-baseline.json。SD卡内容只读，不支持WAV仍保持。
A方案同样例76800像素精确匹配见selected-preview-match.json；主机20项和210个真实C帧缓冲边界组合通过。最终上板结果以visual-device-validation.json和实际截图为准，不能拿预览当实机。

## 文件入口
源码正本本目录，统一记忆../../连续开发记忆统一管理/README_总索引.md。
当前任务20261018-冰川青配色采用.md。
ASCII镜像/产物bee-clock-28-glacier；tools/build.ps1构建。
tools/flash_verified.py核对原备份/板身份后只写bootloader、partition、app，保留NVS/otadata，不erase_flash。
tools/verify_visual_device.py实际CRC双态0像素差异/无PC注时天气真实刷新/音乐导航回归。无卡时明确不计为SD播放通过。

Windows字体光栅用于个人设备原型，商业分发需另审查字库许可。
