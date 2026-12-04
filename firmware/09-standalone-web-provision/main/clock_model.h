#pragma once
#include "clock_render.h"
void clock_model_init(void);
void clock_model_snapshot(clock_view_t *out);
void clock_model_mode(int mode); // 0 live, 1 online demo, 2 offline demo
int clock_model_get_mode(void);
void clock_model_wifi(bool online);
void clock_model_city(const char *name);
void clock_model_weather(int temp,int humidity,int low,int high,int code);
void clock_model_weather_failed(void);

void clock_model_clear_weather(void);
