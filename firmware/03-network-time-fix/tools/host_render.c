#include "clock_render.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint16_t frame[CLOCK_W * CLOCK_H];
int main(int argc, char **argv) {
    if (argc < 3)
        return 2;
    clock_view_t v;
    clock_view_demo(&v, strcmp(argv[2], "offline") != 0);
    if (!strcmp(argv[2], "unknown")) {
        memset(&v, 0, sizeof v);
        strcpy(v.city, "未知");
    }
    if (!strcmp(argv[2], "edge")) {
        v.hour = 23;
        v.minute = 59;
        v.second = 59;
        v.temperature = -15;
        v.low = -20;
        v.high = -10;
        v.weather_code = 95;
        v.weather_stale = true;
        strcpy(v.city, "乌鲁木齐");
    }
    clock_render(frame, &v);
    FILE *f = fopen(argv[1], "wb");
    if (!f)
        return 3;
    for (int i = 0; i < CLOCK_W * CLOCK_H; i++) {
        fputc(frame[i] & 255, f);
        fputc(frame[i] >> 8, f);
    }
    fclose(f);
    return 0;
}
