#pragma once
#include <stdbool.h>
int clock_ui_page(void);
bool clock_ui_set_page(int page);
bool clock_ui_tap(int x,int y); // 串口测试注入，不计入物理触摸证据
