#pragma once
#include <stdint.h>
#include "esp_err.h"
void board_display_init(void);
void board_display_write(int x1,int y1,int x2,int y2,const uint8_t *wire);
void board_i2c_init(void);
void board_rtc_restore(void);
void board_rtc_save(void);

typedef struct {int present,error,control,seconds,oscillator_stop,saved_ok;} board_rtc_diag_t;
void board_rtc_diagnostics(board_rtc_diag_t *out);
