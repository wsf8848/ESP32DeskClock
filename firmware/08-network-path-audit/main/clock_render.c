// 共享可移植渲染器：固件与电脑测试执行同一份代码，不用电脑截图冒充实机。
#include "clock_render.h"
#include "clock_assets.h"
#include <stdio.h>
#include <string.h>
#define RGB(r, g, b) (((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3))
#define WHITE RGB(236, 245, 252)
#define CYAN RGB(84, 217, 244)
#define MUTED RGB(180, 200, 216)
#define SMALL RGB(140, 168, 185)
static uint32_t utf8(const char **s) {
    const unsigned char *p = (const unsigned char *)*s;
    uint32_t cp = *p++;
    if (cp >= 0xf0) {
        cp &= 7;
        for (int i = 0; i < 3 && *p; i++)
            cp = (cp << 6) | (*p++ & 63);
    } else if (cp >= 0xe0) {
        cp &= 15;
        for (int i = 0; i < 2 && *p; i++)
            cp = (cp << 6) | (*p++ & 63);
    } else if (cp >= 0xc0) {
        cp &= 31;
        if (*p)
            cp = (cp << 6) | (*p++ & 63);
    }
    *s = (const char *)p;
    return cp;
}
static const clock_glyph_t *glyph(unsigned f, uint32_t cp) {
    // 资源按(font,codepoint)排序；二分检索中文，不逐字扫描整个字库。
    unsigned lo = 0, hi = clock_glyph_count;
    uint64_t key = ((uint64_t)f << 32) | cp;
    while (lo < hi) {
        unsigned m = (lo + hi) / 2;
        const clock_glyph_t *g = &clock_glyphs[m];
        uint64_t k = ((uint64_t)g->font << 32) | g->cp;
        if (k < key)
            lo = m + 1;
        else
            hi = m;
    }
    return lo < clock_glyph_count && clock_glyphs[lo].font == f && clock_glyphs[lo].cp == cp
               ? &clock_glyphs[lo]
               : NULL;
}
static void blend(uint16_t *fb, int x, int y, uint16_t fg, unsigned a) {
    if (x < 0 || x >= CLOCK_W || y < 0 || y >= CLOCK_H || !a)
        return;
    uint16_t bg = fb[y * CLOCK_W + x];
    unsigned r = (((fg >> 11) & 31) * a + ((bg >> 11) & 31) * (255 - a) + 127) / 255;
    unsigned g = (((fg >> 5) & 63) * a + ((bg >> 5) & 63) * (255 - a) + 127) / 255;
    unsigned b = ((fg & 31) * a + (bg & 31) * (255 - a) + 127) / 255;
    fb[y * CLOCK_W + x] = (r << 11) | (g << 5) | b;
}
static int label(uint16_t *fb, int x, int y, const char *s, unsigned f, uint16_t col, int maxx) {
    while (*s) {
        uint32_t cp = utf8(&s);
        const clock_glyph_t *g = glyph(f, cp);
        if (!g) {
            x += 7;
            continue;
        }
        if (x + g->advance > maxx)
            break;
        for (int j = 0; j < g->h; j++)
            for (int i = 0; i < g->w; i++)
                blend(fb, x + i, y + j, col, clock_alpha[g->offset + j * g->w + i]);
        x += g->advance;
    }
    return x;
}
static int measure(const char *s, unsigned f) {
    int w = 0;
    while (*s) {
        const clock_glyph_t *g = glyph(f, utf8(&s));
        w += g ? g->advance : 7;
    }
    return w;
}
static void icon(uint16_t *fb, int x, int y, unsigned id) {
    const clock_icon_t *ic = &clock_icons[id];
    const uint8_t *p = clock_icon_rgba + ic->offset;
    for (int j = 0; j < ic->h; j++)
        for (int i = 0; i < ic->w; i++, p += 4)
            blend(fb, x + i, y + j, RGB(p[0], p[1], p[2]), p[3]);
}
static unsigned weather_icon(int c) {
    if (c == 0)
        return 1;
    if (c == 1 || c == 2)
        return 0;
    if (c == 3)
        return 4;
    if (c == 45 || c == 48)
        return 5;
    if (c >= 95)
        return 6;
    if ((c >= 71 && c <= 77) || c == 85 || c == 86)
        return 3;
    if (c >= 51 && c <= 82)
        return 2;
    return 7;
}
static const char *weather_text(int c) {
    if (c == 0)
        return "晴";
    if (c == 1 || c == 2)
        return "晴间多云";
    if (c == 3)
        return "阴";
    if (c == 45 || c == 48)
        return "雾";
    if (c >= 95)
        return "雷阵雨";
    if ((c >= 71 && c <= 77) || c == 85 || c == 86)
        return "雪";
    if (c >= 51 && c <= 57)
        return "毛毛雨";
    if (c >= 61 && c <= 67)
        return "雨";
    if (c >= 80 && c <= 82)
        return "阵雨";
    return "未知天气";
}
void clock_view_demo(clock_view_t *v, bool online) {
    memset(v, 0, sizeof(*v));
    v->year = 2026;
    v->month = 10;
    v->day = 15;
    v->weekday = 4;
    v->hour = 20;
    v->minute = 48;
    v->second = 36;
    v->time_valid = true;
    v->wifi_online = online;
    v->weather_valid = true;
    v->temperature = 26;
    v->humidity = 62;
    v->low = 23;
    v->high = 28;
    v->weather_code = 2;
    strcpy(v->city, "深圳");
}
void clock_render(uint16_t *fb, const clock_view_t *v) {
    memcpy(fb, clock_base, CLOCK_W * CLOCK_H * 2);
    char b[64];
    int x = 13;
    if (v->time_valid)
        snprintf(b, sizeof b, "%02d", v->hour);
    else
        strcpy(b, "--");
    x = label(fb, x, 63, b, 0, WHITE, 247);
    x = label(fb, x, 63, ":", 0, CYAN, 247);
    if (v->time_valid)
        snprintf(b, sizeof b, "%02d", v->minute);
    else
        strcpy(b, "--");
    label(fb, x, 63, b, 0, WHITE, 247);
    if (v->time_valid)
        snprintf(b, sizeof b, "%02d", v->second);
    else
        strcpy(b, "--");
    label(fb, 260, 81, b, 1, CYAN, 307);
    if (v->time_valid)
        snprintf(b, sizeof b, "%04d.%02d.%02d", v->year, v->month, v->day);
    else
        strcpy(b, "----.--.--");
    label(fb, 17, 130, b, 2, MUTED, 185);
    const char *days[] = {"星期日", "星期一", "星期二", "星期三", "星期四", "星期五", "星期六"};
    const char *day = v->time_valid ? days[(v->weekday % 7 + 7) % 7] : "未同步";
    label(fb, 302 - measure(day, 3), 130, day, 3, MUTED, 305);
    for (int i = 0; i < 60; i++) {
        int xx = 17 + (i * 483 + 50) / 100;
        for (int j = 0; j < 2; j++)
            fb[152 * CLOCK_W + xx + j] =
                (v->time_valid && i < v->second) ? RGB(59, 154, 179) : RGB(27, 44, 60);
    }
    icon(fb, 249, 11, v->wifi_online ? 9 : 8);
    label(fb, 35, 173, v->city[0] ? v->city : "未知", 4, WHITE, 133);
    const char *wt =
        v->weather_valid ? (v->weather_stale ? "缓存天气" : weather_text(v->weather_code)) : "天气更新中";
    label(fb, 27, 192, wt, 5, MUTED, 140);
    if (v->weather_valid)
        snprintf(b, sizeof b, "%d", v->temperature);
    else
        strcpy(b, "--");
    unsigned temp_font = measure(b, 6) > 53 ? 1 : 6;
    label(fb, 201 - measure(b, temp_font), 173, b, temp_font, WHITE, 202);
    if (v->weather_valid)
        snprintf(b, sizeof b, "%d° / %d°", v->low, v->high);
    else
        strcpy(b, "--° / --°");
    label(fb, 27, 211, b, 7, SMALL, 139); // slash/space atlas added by generator
    if (v->weather_valid)
        snprintf(b, sizeof b, "湿度 %d%%", v->humidity);
    else
        strcpy(b, "湿度 --%");
    label(fb, 151, 211, b, 7, SMALL, 241);
    icon(fb, 237, 168, v->weather_valid ? weather_icon(v->weather_code) : 7);
}

int clock_draw_text(uint16_t *fb,int x,int y,const char *s,unsigned f,uint16_t col,int maxx){return label(fb,x,y,s,f,col,maxx);}
int clock_text_width(const char *s,unsigned f){return measure(s,f);}
