#pragma once
#include <stdbool.h>
typedef struct { char city[64]; double lat,lon; int utc_offset; } clock_location_t;
bool clock_location_parse(const char *json,clock_location_t *out);
