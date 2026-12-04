#pragma once
#include <stdbool.h>
#include <stdint.h>
#define CLOCK_W 320
#define CLOCK_H 240
typedef struct {
    int year,month,day,weekday,hour,minute,second;
    bool time_valid, wifi_online, weather_valid, weather_stale;
    int temperature, humidity, low, high, weather_code;
    char city[64];
} clock_view_t;
void clock_view_demo(clock_view_t *v, bool online);
void clock_render(uint16_t *frame, const clock_view_t *v);

int clock_draw_text(uint16_t *fb,int x,int y,const char *s,unsigned font,uint16_t color,int right);
int clock_text_width(const char *s,unsigned font);
