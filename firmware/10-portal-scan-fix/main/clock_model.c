// 后台数据用短临界区复制，LVGL线程不执行HTTP/NVS。
#include "clock_model.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"
#include "sdkconfig.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static clock_view_t state;
static int mode = 1;
static int64_t weather_at;
void clock_model_init(void) {
  memset(&state, 0, sizeof state);
#ifdef CONFIG_CLOCK_LIVE_DEFAULT
  mode = 0;
#endif
}
void clock_model_mode(int m) {
  portENTER_CRITICAL(&lock);
  mode = m;
  portEXIT_CRITICAL(&lock);
}
int clock_model_get_mode(void) {
  portENTER_CRITICAL(&lock);
  int m = mode;
  portEXIT_CRITICAL(&lock);
  return m;
}
void clock_model_wifi(bool online) {
  portENTER_CRITICAL(&lock);
  state.wifi_online = online;
  portEXIT_CRITICAL(&lock);
}
void clock_model_city(const char *name) {
  portENTER_CRITICAL(&lock);
  snprintf(state.city, sizeof state.city, "%s", name);
  portEXIT_CRITICAL(&lock);
}
void clock_model_weather(int t, int h, int lo, int hi, int c) {
  portENTER_CRITICAL(&lock);
  state.temperature = t;
  state.humidity = h;
  state.low = lo;
  state.high = hi;
  state.weather_code = c;
  state.weather_valid = true;
  state.weather_stale = false;
  weather_at = esp_timer_get_time();
  portEXIT_CRITICAL(&lock);
}
void clock_model_weather_failed(void) {
  portENTER_CRITICAL(&lock);
  state.weather_stale = state.weather_valid;
  portEXIT_CRITICAL(&lock);
}
void clock_model_snapshot(clock_view_t *v) {
  portENTER_CRITICAL(&lock);
  *v = state;
  int m = mode;
  int64_t at = weather_at;
  portEXIT_CRITICAL(&lock);
  if (m) {
    clock_view_demo(v, m == 1);
    return;
  }
  time_t now = time(NULL);
  struct tm tm;
  localtime_r(&now, &tm);
  v->time_valid = tm.tm_year >= 124;
  if (v->time_valid) {
    v->year = tm.tm_year + 1900;
    v->month = tm.tm_mon + 1;
    v->day = tm.tm_mday;
    v->weekday = tm.tm_wday;
    v->hour = tm.tm_hour;
    v->minute = tm.tm_min;
    v->second = tm.tm_sec;
  }
  if (v->weather_valid && esp_timer_get_time() - at > 3600LL * 1000000)
    v->weather_stale = true;
}

void clock_model_clear_weather(void) {
  portENTER_CRITICAL(&lock);
  state.weather_valid = false;
  state.weather_stale = false;
  portEXIT_CRITICAL(&lock);
}
