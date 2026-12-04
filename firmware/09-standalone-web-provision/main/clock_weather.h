#pragma once
#include <stdbool.h>
#include <stddef.h>
typedef struct { int temperature,humidity,low,high,code; } clock_weather_t;
bool clock_weather_parse(const char *json,clock_weather_t *out);
