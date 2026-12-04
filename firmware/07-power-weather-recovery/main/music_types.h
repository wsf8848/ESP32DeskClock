#pragma once
#include <stdint.h>
#include <stdbool.h>
typedef struct {
 bool sd_ready,audio_ready,playing,paused,scanning,limited;
 int count,index,volume,error;uint32_t elapsed_ms,decoded_frames,sample_rate,bytes_output;
 char title[192];
} music_view_t;
