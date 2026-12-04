#include "clock_render.h"
#include "music_render.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern int preview_style;
static uint16_t frame[CLOCK_W * CLOCK_H];
int main(int argc, char **argv) {
    if (argc < 3)
        return 2;
    preview_style=argc>3?atoi(argv[3]):0;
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
    if(strncmp(argv[2],"music",5)==0){music_view_t music={.index=-1,.volume=50,.audio_ready=true};
      if((strcmp(argv[2],"music-playing")==0||strcmp(argv[2],"music-sequence")==0||strcmp(argv[2],"music-repeat")==0)){music.sd_ready=true;music.playing=true;music.count=12;music.index=3;music.elapsed_ms=83500;strcpy(music.title,"学习时光 - Study Time");}
      if(strcmp(argv[2],"music-empty")==0)music.sd_ready=true;
      if(!strcmp(argv[2],"music-sequence"))music.mode=MUSIC_MODE_SEQUENCE;
      if(!strcmp(argv[2],"music-repeat"))music.mode=MUSIC_MODE_REPEAT_ONE;
      music_render(frame,&music);
    }else{clock_render(frame,&v);clock_render_settings_button(frame);}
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
