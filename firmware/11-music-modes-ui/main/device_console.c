// 单一USB会话：JSON命令＋有长度/CRC的RGB565帧。配置不回显密码。
#include "device_console.h"
#include "board_display.h"
#include "board_touch.h"
#include "cJSON.h"
#include "clock_model.h"
#include "clock_network.h"
#include "clock_portal.h"
#include "clock_render.h"
#include "clock_ui.h"
#include "driver/usb_serial_jtag.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "music_player.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
static QueueHandle_t snap_request, snap_ready;
static void restart_task(void*arg){(void)arg;vTaskDelay(pdMS_TO_TICKS(500));esp_restart();}
extern const uint16_t *clock_app_frame(void);
static const char *str(const cJSON *o, const char *key) {
  const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
  return cJSON_IsString(v) ? v->valuestring : NULL;
}
static void reply(const char *s) {
  usb_serial_jtag_write_bytes(s, strlen(s), pdMS_TO_TICKS(1000));
}
static uint32_t crc32(const uint8_t *p, size_t len) {
  uint32_t c = ~0u;
  while (len--) {
    c ^= *p++;
    for (int i = 0; i < 8; i++)
      c = (c >> 1) ^ ((c & 1) ? 0xEDB88320 : 0);
  }
  return ~c;
}
static bool write_all(const void *data, size_t len) {
  const uint8_t *p = data;
  while (len) {
    int n = usb_serial_jtag_write_bytes(p, len > 1024 ? 1024 : len,
                                        pdMS_TO_TICKS(3000));
    if (n <= 0)
      return false;
    p += n;
    len -= n;
  }
  return true;
}
void device_console_poll_ui(void) {
  if (!snap_request)
    return;
  uint8_t token;
  if (xQueueReceive(snap_request, &token, 0) != pdTRUE)
    return;
  // 同LVGL线程完成刷新，再复制已实际flush到SPI的原生RGB565影子帧。
  lv_refr_now(NULL);
  uint8_t *copy = heap_caps_malloc(CLOCK_W * CLOCK_H * 2,
                                   MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (copy)
    memcpy(copy, clock_app_frame(), CLOCK_W * CLOCK_H * 2);
  if (xQueueSend(snap_ready, &copy, 0) != pdTRUE)
    free(copy);
}
static void snap(void) {
  uint8_t token = 1;
  uint8_t *copy = NULL;
  if (xQueueSend(snap_request, &token, 0) != pdTRUE) {
    reply("{\"ok\":false,\"error\":\"busy\"}\n");
    return;
  }
  if (xQueueReceive(snap_ready, &copy, pdMS_TO_TICKS(5000)) != pdTRUE) {
    reply("{\"ok\":false,\"error\":\"UI timeout\"}\n");
    return;
  }
  if (!copy) {
    reply("{\"ok\":false,\"error\":\"no memory\"}\n");
    return;
  }
  uint32_t len = CLOCK_W * CLOCK_H * 2, crc = crc32(copy, len);
  uint8_t header[20] = {'B',
                        'C',
                        'L',
                        'K',
                        '5',
                        '6',
                        '5',
                        '1',
                        CLOCK_W & 255,
                        CLOCK_W >> 8,
                        CLOCK_H & 255,
                        CLOCK_H >> 8,
                        len & 255,
                        (len >> 8) & 255,
                        (len >> 16) & 255,
                        len >> 24,
                        crc & 255,
                        (crc >> 8) & 255,
                        (crc >> 16) & 255,
                        crc >> 24};
  esp_log_level_t old = esp_log_level_get("*");
  esp_log_level_set("*", ESP_LOG_NONE);
  fflush(stdout);
  bool ok = write_all(header, sizeof header) && write_all(copy, len);
  free(copy);
  usb_serial_jtag_wait_tx_done(pdMS_TO_TICKS(3000));
  esp_log_level_set("*", old);
  if (!ok)
    ESP_LOGW("USB", "Capture transmission timed out");
}
static void command(char *line) {
  cJSON *o = cJSON_Parse(line);
  if (!o) {
    reply("{\"ok\":false,\"error\":\"invalid JSON\"}\n");
    return;
  }
  const char *cmd = str(o, "cmd");
  esp_err_t err = ESP_ERR_INVALID_ARG;
  if (cmd && strcmp(cmd, "snap") == 0) {
    cJSON_Delete(o);
    snap();
    return;
  }
  if (cmd && strcmp(cmd, "status") == 0) {
    clock_view_t v;
    clock_model_snapshot(&v);
    cJSON *result = cJSON_CreateObject();
    if (!result) {
      cJSON_Delete(o);
      reply("{\"ok\":false,\"error\":\"no memory\"}\n");
      return;
    }
    cJSON_AddBoolToObject(result, "ok", true);
    cJSON_AddStringToObject(result, "version", "0.11.0");
    cJSON_AddNumberToObject(result, "page", clock_ui_page());
    board_rtc_diag_t rd;
    board_rtc_diagnostics(&rd);
    cJSON *rtc = cJSON_AddObjectToObject(result, "rtc");
    cJSON_AddBoolToObject(rtc, "present", rd.present);
    cJSON_AddNumberToObject(rtc, "error", rd.error);
    cJSON_AddNumberToObject(rtc, "control", rd.control);
    cJSON_AddBoolToObject(rtc, "oscillator_stop", rd.oscillator_stop);
    cJSON_AddBoolToObject(rtc, "saved_verified", rd.saved_ok);

    cJSON_AddNumberToObject(result, "touch_controller",
                            board_touch_controller());
    cJSON_AddNumberToObject(result, "physical_touch_samples",
                            board_touch_events());
    music_view_t music;
    music_player_snapshot(&music);
    cJSON *mus = cJSON_AddObjectToObject(result, "music");
    cJSON_AddBoolToObject(mus, "sd_ready", music.sd_ready);
    cJSON_AddBoolToObject(mus, "audio_ready", music.audio_ready);
    cJSON_AddBoolToObject(mus, "playing", music.playing);
    cJSON_AddBoolToObject(mus, "paused", music.paused);
    cJSON_AddBoolToObject(mus, "scanning", music.scanning);
    cJSON_AddNumberToObject(mus, "count", music.count);
    cJSON_AddNumberToObject(mus, "index", music.index);
    cJSON_AddNumberToObject(mus,"mode",music.mode);
    cJSON_AddNumberToObject(mus,"mode_save_error",music.mode_save_error);
    cJSON_AddNumberToObject(mus,"track_starts",music.track_starts);
    cJSON_AddNumberToObject(mus,"natural_ends",music.natural_ends);
    cJSON_AddNumberToObject(mus, "volume", music.volume);
    cJSON_AddNumberToObject(mus, "error", music.error);
    cJSON_AddNumberToObject(mus, "elapsed_ms", music.elapsed_ms);
    cJSON_AddNumberToObject(mus, "decoded_frames", music.decoded_frames);
    cJSON_AddNumberToObject(mus, "sample_rate", music.sample_rate);
    cJSON_AddNumberToObject(mus, "bytes_output", music.bytes_output);
    cJSON_AddStringToObject(mus, "title", music.title);

    cJSON_AddNumberToObject(result, "width", 320);
    cJSON_AddNumberToObject(result, "height", 240);
    cJSON_AddNumberToObject(result, "mode", clock_model_get_mode());
    cJSON_AddBoolToObject(result, "wifi", clock_network_online());
    cJSON_AddBoolToObject(result, "ntp_synced", clock_network_time_synced());
    clock_network_diag_t diagnostics;
    clock_network_diag(&diagnostics);
    clock_portal_view_t pv;clock_portal_snapshot(&pv);
    cJSON *portal=cJSON_AddObjectToObject(result,"portal");
    cJSON_AddBoolToObject(portal,"scanning",pv.scanning);cJSON_AddNumberToObject(portal,"scan_error",pv.scan_error);cJSON_AddNumberToObject(portal,"scan_generation",pv.scan_generation);
    cJSON_AddBoolToObject(portal,"active",pv.active);cJSON_AddStringToObject(portal,"ssid",pv.ssid);cJSON_AddStringToObject(portal,"station_ip",pv.station_ip);
    cJSON_AddBoolToObject(result,"provision_pending",diagnostics.provision_pending);
    cJSON_AddNumberToObject(result,"weather_successes",diagnostics.weather_successes);cJSON_AddNumberToObject(result,"last_weather_ms",diagnostics.last_weather_ms);
    cJSON_AddNumberToObject(result,"location_successes",diagnostics.location_successes);
    cJSON_AddBoolToObject(result, "auto_city", diagnostics.auto_city);
    cJSON_AddBoolToObject(result, "ip_location_valid",
                          diagnostics.ip_location_valid);
    cJSON_AddStringToObject(
        result, "location_source",
        diagnostics.auto_city
            ? (diagnostics.ip_location_valid ? "ip" : "manual_fallback")
            : "manual");
    cJSON_AddBoolToObject(result, "wifi_saved", diagnostics.wifi_saved);
    cJSON_AddNumberToObject(result, "wifi_save_result",
                            diagnostics.save_result);
    cJSON_AddNumberToObject(result, "location_error",
                            diagnostics.location_error);
    cJSON_AddStringToObject(result, "time_source", clock_network_time_source());

    cJSON_AddBoolToObject(result, "time_valid", v.time_valid);
    cJSON_AddBoolToObject(result, "weather_valid", v.weather_valid);
    cJSON_AddBoolToObject(result, "weather_stale", v.weather_stale);
    cJSON_AddStringToObject(result, "city", v.city);
    cJSON_AddNumberToObject(result, "epoch", (double)time(NULL));
    cJSON_AddNumberToObject(result, "uptime_ms", esp_timer_get_time() / 1000);
    cJSON_AddNumberToObject(result, "free_internal",
                            heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    cJSON_AddNumberToObject(result, "free_psram",
                            heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    cJSON_AddNumberToObject(result, "temperature", v.temperature);
    cJSON_AddNumberToObject(result, "humidity", v.humidity);
    cJSON_AddNumberToObject(result, "weather_code", v.weather_code);
    char *encoded = cJSON_PrintUnformatted(result);
    if (encoded) {
      reply(encoded);
      reply("\n");
      cJSON_free(encoded);
    }
    cJSON_Delete(result);
    cJSON_Delete(o);
    return;
  }
  if (cmd && strcmp(cmd, "mode") == 0) {
    const char *m = str(o, "value");
    if (m) {
      if (!strcmp(m, "online")) {
        clock_model_mode(1);
        err = ESP_OK;
      } else if (!strcmp(m, "offline")) {
        clock_model_mode(2);
        err = ESP_OK;
      } else if (!strcmp(m, "live")) {
        clock_model_mode(0);
        clock_network_start();
        err = ESP_OK;
      }
    }
  }
  if (cmd && strcmp(cmd, "wifi") == 0) {
    const char *ssid = str(o, "ssid"), *pass = str(o, "password");
    if (ssid && pass)
      err = clock_network_config(ssid, pass);
  }
  if (cmd && strcmp(cmd, "city") == 0) {
    const char *name = str(o, "name"), *tz = str(o, "tz");
    cJSON *lat = cJSON_GetObjectItemCaseSensitive(o, "lat"),
          *lon = cJSON_GetObjectItemCaseSensitive(o, "lon");
    if (name && tz && cJSON_IsNumber(lat) && cJSON_IsNumber(lon))
      err = clock_network_city(name, lat->valuedouble, lon->valuedouble, tz);
  }
  if (cmd && strcmp(cmd, "wifi_save") == 0)
    err = clock_network_save_current();
  if (cmd && strcmp(cmd, "location_auto") == 0) {
    cJSON *enabled = cJSON_GetObjectItemCaseSensitive(o, "enabled");
    if (cJSON_IsBool(enabled))
      err = clock_network_auto_city(cJSON_IsTrue(enabled));
  }
  if (cmd && strcmp(cmd, "time_usb") == 0) {
    cJSON *epoch = cJSON_GetObjectItemCaseSensitive(o, "epoch");
    if (cJSON_IsNumber(epoch))
      err = clock_network_set_usb_time((int64_t)epoch->valuedouble);
  }
  if(cmd&&strcmp(cmd,"restart")==0)err=xTaskCreate(restart_task,"restart",2048,NULL,2,NULL)==pdPASS?ESP_OK:ESP_ERR_NO_MEM;
  if(cmd&&strcmp(cmd,"portal_info")==0){
    clock_portal_view_t pv;clock_portal_snapshot(&pv);cJSON*j=cJSON_CreateObject();
    cJSON_AddBoolToObject(j,"ok",true);cJSON_AddStringToObject(j,"ssid",pv.ssid);cJSON_AddStringToObject(j,"key",pv.key);
    char*body=cJSON_PrintUnformatted(j);cJSON_Delete(j);if(body){reply(body);reply("\n");memset(body,0,strlen(body));free(body);}cJSON_Delete(o);return;
  }
  if(cmd&&strcmp(cmd,"portal")==0)err=clock_network_portal(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o,"enabled")));
  if (cmd && strcmp(cmd, "wifi_bg_test") == 0)
    err = clock_network_bg_test(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "enabled")));
  if (cmd && strcmp(cmd, "net_probe") == 0)
    err = clock_network_probe();
  if (cmd && strcmp(cmd, "page") == 0) {
    const char *page = str(o, "value");
    if (page)
      err = clock_ui_set_page(strcmp(page, "music") == 0   ? 1
                              : strcmp(page, "setup") == 0 ? 2
                                : strcmp(page, "clock") == 0 ? 0
                                                           : -1)
                ? ESP_OK
                : ESP_ERR_INVALID_ARG;
  }
  if (cmd && strcmp(cmd, "tap_test") == 0) {
    cJSON *x = cJSON_GetObjectItemCaseSensitive(o, "x"),
          *y = cJSON_GetObjectItemCaseSensitive(o, "y");
    if (cJSON_IsNumber(x) && cJSON_IsNumber(y))
      err =
          clock_ui_tap(x->valueint, y->valueint) ? ESP_OK : ESP_ERR_INVALID_ARG;
  }
  if (cmd && strcmp(cmd, "music") == 0) {
    const char *action = str(o, "action");
    int value = 0;
    cJSON *v = cJSON_GetObjectItemCaseSensitive(o, "value");
    if (cJSON_IsNumber(v))
      value = v->valueint;
    if (action) {
      music_command_t command = !strcmp(action, "play")       ? MUSIC_PLAY_PAUSE
                                : !strcmp(action, "next")     ? MUSIC_NEXT
                                : !strcmp(action, "previous") ? MUSIC_PREVIOUS
                                : !strcmp(action, "volume")   ? MUSIC_SET_VOLUME
                                : !strcmp(action, "rescan")   ? MUSIC_RESCAN
                                : !strcmp(action, "mode") ? MUSIC_SET_MODE
                                : !strcmp(action,"cycle_mode") ? MUSIC_CYCLE_MODE
                                : !strcmp(action, "stop")     ? MUSIC_STOP
                                                              : 0;
      err = music_player_command(command, value);
    }
  }
  if (cmd && strcmp(cmd, "refresh") == 0) {
    clock_network_refresh();
    err = ESP_OK;
  }
  // 含密码的JSON字符串删除前清零；串口输入缓存也由调用方清零。
  cJSON *password = cJSON_GetObjectItemCaseSensitive(o, "password");
  if (cJSON_IsString(password))
    memset(password->valuestring, 0, strlen(password->valuestring));
  cJSON_Delete(o);
  reply(err == ESP_OK ? "{\"ok\":true,\"accepted\":true}\n"
                      : "{\"ok\":false,\"error\":\"invalid or queue full\"}\n");
}
static void console_task(void *arg) {
  (void)arg;
  char line[768];
  size_t used = 0;
  bool overflow = false;
  uint8_t c;
  while (1) {
    if (usb_serial_jtag_read_bytes(&c, 1, pdMS_TO_TICKS(200)) != 1)
      continue;
    if (c == '\n') {
      if (!overflow) {
        line[used] = 0;
        command(line);
      } else
        reply("{\"ok\":false,\"error\":\"line too long\"}\n");
      memset(line, 0, sizeof line);
      used = 0;
      overflow = false;
    } else if (c != '\r') {
      if (used < sizeof line - 1)
        line[used++] = c;
      else
        overflow = true;
    }
  }
}
void device_console_start(void) {
  snap_request = xQueueCreate(1, 1);
  snap_ready = xQueueCreate(1, sizeof(uint8_t *));
  assert(snap_request && snap_ready);
  usb_serial_jtag_driver_config_t cfg = {.rx_buffer_size = 2048,
                                         .tx_buffer_size = 4096};
  ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&cfg));
  ESP_ERROR_CHECK(xTaskCreate(console_task, "clock_usb", 8192, NULL, 3, NULL) ==
                          pdPASS
                      ? ESP_OK
                      : ESP_ERR_NO_MEM);
}
