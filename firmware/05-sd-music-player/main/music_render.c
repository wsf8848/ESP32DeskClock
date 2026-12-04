// 与时钟保持同一深空冰蓝视觉，所有绘制可在PC使用同一C代码复现。
#include "music_render.h"
#include "clock_render.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define RGB(r, g, b) ((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3))
#define WHITE RGB(236, 245, 252)
#define CYAN RGB(84, 217, 244)
#define MUTED RGB(128, 153, 172)
#define CARD RGB(16, 29, 42)
static void pixel(uint16_t *f, int x, int y, uint16_t c) {
  if (x >= 0 && x < 320 && y >= 0 && y < 240)
    f[y * 320 + x] = c;
}
static void rect(uint16_t *f, int x1, int y1, int x2, int y2, uint16_t c) {
  for (int y = y1; y <= y2; y++)
    for (int x = x1; x <= x2; x++)
      pixel(f, x, y, c);
}
static void line(uint16_t *f, int x, int y, int xx, int yy, uint16_t c) {
  int dx = abs(xx - x), sx = x < xx ? 1 : -1, dy = -abs(yy - y),
      sy = y < yy ? 1 : -1, err = dx + dy;
  for (;;) {
    pixel(f, x, y, c);
    if (x == xx && y == yy)
      break;
    int e = 2 * err;
    if (e >= dy) {
      err += dy;
      x += sx;
    }
    if (e <= dx) {
      err += dx;
      y += sy;
    }
  }
}
static void circle(uint16_t *f, int cx, int cy, int radius, uint16_t color,
                   bool fill) {
  for (int y = -radius; y <= radius; y++)
    for (int x = -radius; x <= radius; x++) {
      int r = x * x + y * y;
      if (r <= radius * radius && (fill || r >= (radius - 1) * (radius - 1)))
        pixel(f, cx + x, cy + y, color);
    }
}
static void text(uint16_t *f, int x, int y, const char *s, uint16_t c,
                 int right) {
  clock_draw_text(f, x, y, s, 4, c, right);
}
static void triangle(uint16_t *f, int x, int y, bool forward, uint16_t c) {
  for (int i = 0; i < 13; i++) {
    int h = 12 - i;
    int xx = forward ? x + i : x - i;
    line(f, xx, y - h, xx, y + h, c);
  }
}
void clock_render_settings_button(uint16_t *f) {
  circle(f, 303, 227, 11, RGB(12, 27, 40), true);
  circle(f, 303, 227, 7, CYAN, false);
  circle(f, 303, 227, 3, CYAN, false);
  for (int i = 0; i < 8; i++) {
    double a = i * 3.141592653589793 / 4;
    int x = 303 + (int)round(cos(a) * 8), y = 227 + (int)round(sin(a) * 8);
    line(f, x, y, 303 + (int)round(cos(a) * 10), 227 + (int)round(sin(a) * 10),
         CYAN);
  }
}
void music_render(uint16_t *f, const music_view_t *m) {
  for (int y = 0; y < 240; y++)
    for (int x = 0; x < 320; x++)
      f[y * 320 + x] = RGB(7, 12 + (240 - y) / 60, 20 + (240 - y) / 40);
  line(f, 20, 20, 12, 27, CYAN);
  line(f, 12, 27, 20, 34, CYAN);
  text(f, 35, 18, "音乐播放器", WHITE, 219);
  text(f, 239, 19, "随机播放", CYAN, 314);
  line(f, 14, 43, 305, 43, RGB(31, 51, 67));
  rect(f, 14, 54, 305, 119, CARD);
  const char *title = m->title[0]     ? m->title
                      : m->scanning   ? "正在读取内存卡"
                      : !m->sd_ready  ? "请插入音乐内存卡"
                      : m->count == 0 ? "内存卡没有MP3音乐"
                                      : "点击播放随机选曲";
  // 长曲名逐字滚动，暂停时保持当前位置；不让字形画到卡片外。
  if (m->title[0] && clock_text_width(title, 4) > 258 && m->elapsed_ms > 1400) {
    unsigned count = 0;
    for (const unsigned char *p = (const unsigned char *)title; *p; p++)
      if ((*p & 0xc0) != 0x80)
        count++;
    unsigned skip = count ? ((m->elapsed_ms - 1400) / 700) % (count + 4) : 0;
    while (*title && skip) {
      title++;
      while (((unsigned char)*title & 0xc0) == 0x80)
        title++;
      skip--;
    }
  }
  text(f, 26, 65, title, WHITE, 282);
  // 重读卡入口，与右侧卡片点击区域一致。
  circle(f, 290, 106, 6, MUTED, false);
  line(f, 294, 100, 296, 105, MUTED);
  line(f, 291, 104, 296, 105, MUTED);
  char info[80];
  if (m->scanning)
    snprintf(info, sizeof info, "正在扫描 MP3");
  else if (!m->sd_ready)
    snprintf(info, sizeof info, "SD卡未就绪  点击右侧重读");
  else if (!m->count)
    snprintf(info, sizeof info, "将 MP3 放入卡内后点击重读");
  else
    snprintf(info, sizeof info, "%s  %d / %d%s",
             m->playing  ? "正在播放"
             : m->paused ? "已暂停"
                         : "已就绪",
             m->index < 0 ? 0 : m->index + 1, m->count,
             m->limited ? "  已达扫描上限" : "");
  text(f, 26, 91, info, MUTED, 294);
  circle(f, 72, 154, 20, RGB(29, 50, 66), true);
  circle(f, 248, 154, 20, RGB(29, 50, 66), true);
  circle(f, 160, 154, 27, CYAN, true);
  triangle(f, 76, 154, false, WHITE);
  rect(f, 59, 142, 61, 166, WHITE);
  triangle(f, 244, 154, true, WHITE);
  rect(f, 260, 142, 262, 166, WHITE);
  if (m->playing) {
    rect(f, 151, 144, 156, 165, RGB(8, 25, 38));
    rect(f, 164, 144, 169, 165, RGB(8, 25, 38));
  } else
    triangle(f, 156, 154, true, RGB(8, 25, 38));
  unsigned seconds = m->elapsed_ms / 1000;
  snprintf(info, sizeof info, "%02u:%02u", seconds / 60, seconds % 60);
  clock_draw_text(f, 140, 186, info, 2, MUTED, 200);
  rect(f, 87, 218, 239, 221, RGB(36, 57, 72));
  int knob = 88 + m->volume * 150 / 100;
  rect(f, 88, 218, knob, 221, CYAN);
  circle(f, knob, 219, 5, WHITE, true);
  line(f, 38, 219, 51, 219, WHITE);
  line(f, 270, 219, 283, 219, WHITE);
  line(f, 276, 213, 276, 225, WHITE);
  snprintf(info, sizeof info, "%d%%", m->volume);
  clock_draw_text(f, 148, 201, info, 7, MUTED, 220);
  // 点击状态卡右侧重扫卡；播放错误显示错误状态而不伪装正在播放。
  if (m->error && m->sd_ready && m->count && !m->playing)
    text(f, 15, 184, "播放异常", RGB(255, 99, 117), 130);
}
