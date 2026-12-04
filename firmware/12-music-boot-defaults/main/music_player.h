#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "music_types.h"

typedef enum {MUSIC_PLAY_PAUSE=1,MUSIC_NEXT,MUSIC_PREVIOUS,MUSIC_SET_VOLUME,MUSIC_RESCAN,MUSIC_STOP,MUSIC_SET_MODE,MUSIC_CYCLE_MODE} music_command_t;
void music_player_init(void);
void music_player_snapshot(music_view_t *out);
esp_err_t music_player_command(music_command_t command,int value);
