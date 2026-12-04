#pragma once
#include <stdint.h>
typedef struct { uint32_t cp, offset; uint16_t w,h,advance; uint8_t font; } clock_glyph_t;
typedef struct { uint32_t offset; uint16_t w,h; } clock_icon_t;
extern const uint16_t clock_base[];
extern const uint8_t clock_alpha[], clock_icon_rgba[];
extern const clock_glyph_t clock_glyphs[];
extern const clock_icon_t clock_icons[];
extern const unsigned clock_glyph_count;
