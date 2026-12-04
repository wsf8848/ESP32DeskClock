#include "board_display.h"
#include "board_touch.h"
#include "clock_model.h"
#include "clock_network.h"
#include "clock_portal.h"
#include "portal_render.h"
#include "clock_ui.h"
#include "device_console.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "music_player.h"
#include "music_render.h"
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
static uint16_t *frame;
static uint8_t *draw_buffer;
static uint16_t *sent_frame;
static lv_obj_t *canvas;
static clock_view_t previous;
static bool first = true;
static _Atomic int current_page, requested_page = -1, injected_tap = -1;
static music_view_t previous_music;
int clock_ui_page(void) { return current_page; }
bool clock_ui_set_page(int page) {
  if (page < 0 || page > 2)
    return false;
  requested_page = page;
  return true;
}
bool clock_ui_tap(int x, int y) {
  if (x < 0 || x >= 320 || y < 0 || y >= 240)
    return false;
  injected_tap = (y << 16) | x;
  return true;
}
static void handle_tap(int x, int y) {
  if(current_page==2) {
    if(x<65&&y<42){current_page=0;first=true;return;}
    if(y>=180){clock_network_portal(x<160);first=true;}
    return;
  }
  if (current_page == 0) {
    if(x>=235&&y<40){current_page=2;first=true;clock_network_portal(true);return;}
    if (x >= 264 && x <= 308 && y >= 189 && y <= 233) {
      current_page = 1;
      first = true;
    }
    return;
  }
  if(y<44&&x>=216){music_player_command(MUSIC_CYCLE_MODE,0);return;}
  if (x < 55 && y < 47) {
    current_page = 0;
    first = true;
    return;
  }
  if (y >= 51 && y <= 116 && x >= 266) {
    music_player_command(MUSIC_RESCAN, 0);
    return;
  }
  if (y >= 125 && y <= 189) {
    if (x < 119)
      music_player_command(MUSIC_PREVIOUS, 0);
    else if (x > 201)
      music_player_command(MUSIC_NEXT, 0);
    else
      music_player_command(MUSIC_PLAY_PAUSE, 0);
    return;
  }
  if (y >= 200) {
    music_view_t v;
    music_player_snapshot(&v);
    int value = v.volume;
    if (x < 70)
      value -= 5;
    else if (x > 255)
      value += 5;
    else
      value = (x - 88) * 100 / 150;
    if (value < 0)
      value = 0;
    if (value > 100)
      value = 100;
    music_player_command(MUSIC_SET_VOLUME, value);
  }
}
static void on_click(lv_event_t *event) {
  (void)event;
  lv_indev_t *indev = lv_indev_active();
  if (!indev)
    return;
  lv_point_t point;
  lv_indev_get_point(indev, &point);
  handle_tap(point.x, point.y);
}
static void on_volume_drag(lv_event_t *event) {
  (void)event;
  if (current_page != 1)
    return;
  lv_indev_t *indev = lv_indev_active();
  if (!indev)
    return;
  lv_point_t point;
  lv_indev_get_point(indev, &point);
  if (point.y >= 202 && point.x >= 75 && point.x <= 250) {
    int value = (point.x - 88) * 100 / 150;
    if (value < 0)
      value = 0;
    if (value > 100)
      value = 100;
    music_view_t state;
    music_player_snapshot(&state);
    if (value != state.volume)
      music_player_command(MUSIC_SET_VOLUME, value);
  }
}
static void touch_read(lv_indev_t *indev, lv_indev_data_t *data) {
  (void)indev;
  static int x, y;
  int tx, ty;
  if (board_touch_read(&tx, &ty)) {
    x = tx;
    y = ty;
    data->state = LV_INDEV_STATE_PRESSED;
  } else
    data->state = LV_INDEV_STATE_RELEASED;
  data->point.x = x;
  data->point.y = y;
}

// 抓屏由LVGL定时器处理；console只排队，不跨线程读写LVGL。
extern void device_console_poll_ui(void);
static void tick(void *arg) {
  (void)arg;
  lv_tick_inc(2);
}
static void flush(lv_display_t *disp, const lv_area_t *a, uint8_t *px) {
  unsigned count = lv_area_get_width(a) * lv_area_get_height(a);
  // 抓取真正交给SPI的LVGL像素，而不是只复制模型源图。
  int width = lv_area_get_width(a);
  for (int row = a->y1; row <= a->y2; row++)
    memcpy(sent_frame + row * CLOCK_W + a->x1, px + (row - a->y1) * width * 2,
           width * 2);
  lv_draw_sw_rgb565_swap(px, count);
  board_display_write(a->x1, a->y1, a->x2 + 1, a->y2 + 1, px);
  lv_display_flush_ready(disp);
}
static void refresh(lv_timer_t *timer) {
  (void)timer;
  int page = atomic_exchange(&requested_page, -1);
  if (page >= 0) {
    current_page = page;
    first = true;
  }
  int tap = atomic_exchange(&injected_tap, -1);
  if (tap >= 0)
    handle_tap(tap & 0xffff, tap >> 16);
  if (current_page == 0) {
    clock_view_t v;
    clock_model_snapshot(&v);
    if (first || memcmp(&v, &previous, sizeof v)) {
      clock_render(frame, &v);
      clock_render_settings_button(frame);
      lv_obj_invalidate(canvas);
      previous = v;
      first = false;
    }
  } else if(current_page==2) {
    static clock_portal_view_t prev;
    clock_portal_view_t v;clock_portal_snapshot(&v);
    if(first||memcmp(&prev,&v,sizeof v)){portal_render(frame,&v);lv_obj_invalidate(canvas);prev=v;first=false;}
  } else {
    music_view_t v;
    music_player_snapshot(&v);
    if (first || memcmp(&v, &previous_music, sizeof v)) {
      music_render(frame, &v);
      lv_obj_invalidate(canvas);
      previous_music = v;
      first = false;
    }
  }
  device_console_poll_ui();
}
const uint16_t *clock_app_frame(void) { return sent_frame; }
static void ui_task(void *arg) {
  (void)arg;
  lv_init();
  frame = heap_caps_malloc(CLOCK_W * CLOCK_H * 2,
                           MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  sent_frame = heap_caps_calloc(CLOCK_W * CLOCK_H, 2,
                                MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  draw_buffer =
      heap_caps_malloc(CLOCK_W * 24 * 2, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
  assert(frame && sent_frame && draw_buffer);
  lv_display_t *disp = lv_display_create(CLOCK_W, CLOCK_H);
  lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
  lv_display_set_buffers(disp, draw_buffer, NULL, CLOCK_W * 24 * 2,
                         LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(disp, flush);
  lv_obj_set_style_pad_all(lv_screen_active(), 0, 0);
  lv_obj_set_style_border_width(lv_screen_active(), 0, 0);
  lv_obj_set_scrollable(lv_screen_active(), false);
  canvas = lv_canvas_create(lv_screen_active());
  lv_obj_set_pos(canvas, 0, 0);
  lv_canvas_set_buffer(canvas, frame, CLOCK_W, CLOCK_H, LV_COLOR_FORMAT_RGB565);
  lv_obj_set_clickable(canvas, true);
  lv_obj_add_event_cb(canvas, on_click, LV_EVENT_CLICKED, NULL);
  lv_obj_add_event_cb(canvas, on_volume_drag, LV_EVENT_PRESSING, NULL);
  lv_obj_set_scrollable(canvas, false);
  lv_indev_t *touch = lv_indev_create();
  lv_indev_set_type(touch, LV_INDEV_TYPE_POINTER);
  lv_indev_set_display(touch, disp);
  lv_indev_set_read_cb(touch, touch_read);
  lv_timer_create(refresh, 100, NULL);
  refresh(NULL);
  const esp_timer_create_args_t a = {.callback = tick, .name = "lv_tick"};
  esp_timer_handle_t t;
  ESP_ERROR_CHECK(esp_timer_create(&a, &t));
  ESP_ERROR_CHECK(esp_timer_start_periodic(t, 2000));
  while (1) {
    uint32_t ms = lv_timer_handler();
    vTaskDelay(pdMS_TO_TICKS(ms < 5 ? 5 : ms > 30 ? 30 : ms));
  }
}
void app_main(void) {
  ESP_LOGI("CLOCK", "v0.14.0 native landscape 320x240 / real-data default; "
                    "static gate verified; no flash erase");
  clock_model_init();
  clock_network_init();
  board_i2c_init();
  board_rtc_restore();
  board_display_init();
  board_touch_init();
  music_player_init();
  ESP_ERROR_CHECK(xTaskCreatePinnedToCore(ui_task, "clock_ui", 12288, NULL, 4,
                                          NULL, 1) == pdPASS
                      ? ESP_OK
                      : ESP_ERR_NO_MEM);
  device_console_start();
  if (clock_model_get_mode() == 0)
    clock_network_start();
}
