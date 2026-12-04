#pragma once
#include <stdbool.h>
#include <stdint.h>
bool clock_parse_http_date(const char *value,int64_t *epoch);
