# Changelog

## 0.6.0 — 2026-10-15 显示端序/180度旋转候选
- 根据用户实体花屏偏色反馈审计LCD寄存器，而非用软件抓屏代替实体色彩结论。
- RAMCTRL B0第二字节E8→E0（ENDIAN=0/MSB-first），保留LVGL RGB565软件交换，避免双重端序转换。依据本地ST7789T3数据手册第258页。
- CONFIG_CLOCK_LCD_ROTATE_180=y，MADCTL E8→28，触摸坐标同步反转；SPI40→20MHz保守验证。
- UI、MP3、网络与NVS不变；完整实际结果与未验证边界见统一记忆。
