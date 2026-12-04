#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
void clock_network_init(void);
void clock_network_start(void);
esp_err_t clock_network_config(const char *ssid,const char *password);
esp_err_t clock_network_city(const char *name,double lat,double lon,const char *tz);
void clock_network_refresh(void);
bool clock_network_online(void);

// 本次启动曾收到NTP校时回调，不抢读SNTP一次性状态。
bool clock_network_time_synced(void);

typedef struct {bool auto_city,ip_location_valid,wifi_saved;bool provision_pending;int save_result,location_error;uint32_t weather_successes,location_successes,last_weather_ms;} clock_network_diag_t;
void clock_network_diag(clock_network_diag_t *out);
esp_err_t clock_network_save_current(void);
esp_err_t clock_network_auto_city(bool enabled);
esp_err_t clock_network_set_usb_time(int64_t epoch);
const char *clock_network_time_source(void);

esp_err_t clock_network_probe(void);

esp_err_t clock_network_bg_test(bool enabled);

esp_err_t clock_network_portal(bool enabled);

esp_err_t clock_network_scan(void);
