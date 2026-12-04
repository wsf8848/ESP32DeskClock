#include "board_display.h"
#include "clock_model.h"
#include "clock_network.h"
#include "device_console.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"
#include <stdio.h>
#include <string.h>
static uint16_t *frame;
static uint8_t *draw_buffer;
static uint16_t *sent_frame;
static lv_obj_t *canvas;
static clock_view_t previous;
static bool first = true;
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
        memcpy(sent_frame + row * CLOCK_W + a->x1, px + (row - a->y1) * width * 2, width * 2);
    lv_draw_sw_rgb565_swap(px, count);
    board_display_write(a->x1, a->y1, a->x2 + 1, a->y2 + 1, px);
    lv_display_flush_ready(disp);
}
static void refresh(lv_timer_t *timer) {
    (void)timer;
    clock_view_t v;
    clock_model_snapshot(&v);
    if (first || memcmp(&v, &previous, sizeof v)) {
        clock_render(frame, &v);
        lv_obj_invalidate(canvas);
        previous = v;
        first = false;
    }
    device_console_poll_ui();
}
const uint16_t *clock_app_frame(void) {
    return sent_frame;
}
static void ui_task(void *arg) {
    (void)arg;
    lv_init();
    frame = heap_caps_malloc(CLOCK_W * CLOCK_H * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    sent_frame = heap_caps_calloc(CLOCK_W * CLOCK_H, 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    draw_buffer = heap_caps_malloc(CLOCK_W * 24 * 2, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    assert(frame && sent_frame && draw_buffer);
    lv_display_t *disp = lv_display_create(CLOCK_W, CLOCK_H);
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(disp, draw_buffer, NULL, CLOCK_W * 24 * 2, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(disp, flush);
    lv_obj_set_style_pad_all(lv_screen_active(), 0, 0);
    lv_obj_set_style_border_width(lv_screen_active(), 0, 0);
    lv_obj_set_scrollable(lv_screen_active(), false);
    canvas = lv_canvas_create(lv_screen_active());
    lv_obj_set_pos(canvas, 0, 0);
    lv_canvas_set_buffer(canvas, frame, CLOCK_W, CLOCK_H, LV_COLOR_FORMAT_RGB565);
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
    ESP_LOGI("CLOCK", "v0.2.0 native landscape 320x240 / real-data default; static gate verified; no flash erase");
    clock_model_init();
    clock_network_init();
    board_i2c_init();
    board_rtc_restore();
    board_display_init();
    ESP_ERROR_CHECK(xTaskCreatePinnedToCore(ui_task, "clock_ui", 12288, NULL, 4, NULL, 1) == pdPASS
                        ? ESP_OK
                        : ESP_ERR_NO_MEM);
    device_console_start();
    if (clock_model_get_mode() == 0)
        clock_network_start();
}
