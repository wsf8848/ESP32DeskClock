#pragma once
#include <stdbool.h>
#include <stdint.h>
int music_choose_random(int count,int current,uint32_t random);
bool music_is_mp3(const char *name);

#include "music_types.h"
int music_choose_track(int count,int current,music_mode_t mode,int direction,bool natural,uint32_t random);
