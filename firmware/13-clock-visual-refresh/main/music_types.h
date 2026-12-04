#pragma once
#include <stdint.h>
#include <stdbool.h>
typedef enum {MUSIC_MODE_RANDOM=0,MUSIC_MODE_SEQUENCE=1,MUSIC_MODE_REPEAT_ONE=2} music_mode_t;
typedef struct {
 bool sd_ready,audio_ready,playing,paused,scanning,limited;
 int count,index,volume,error;music_mode_t mode;int mode_save_error;uint32_t track_starts,natural_ends;uint32_t elapsed_ms,decoded_frames,sample_rate,bytes_output;
 char title[192];
} music_view_t;
