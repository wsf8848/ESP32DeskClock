#pragma once
#include <stdbool.h>
#include <stdint.h>
void board_touch_init(void);
bool board_touch_read(int *x,int *y);
int board_touch_controller(void);
uint32_t board_touch_events(void);
