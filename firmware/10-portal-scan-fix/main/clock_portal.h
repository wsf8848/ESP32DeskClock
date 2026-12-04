#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "esp_wifi.h"
typedef struct { bool active; char ssid[33], key[17], station_ip[16]; int error; bool scanning; int scan_error; uint32_t generation,scan_generation; } clock_portal_view_t;
// 仅network worker修改Wi-Fi模式；HTTP/DNS/触摸不直接改连接。
void clock_portal_init(void);
esp_err_t clock_portal_apply(bool enabled);
void clock_portal_snapshot(clock_portal_view_t *out);
void clock_portal_scan_done(void);
void clock_portal_station_changed(void);
void clock_portal_maintain(bool provision_pending);

void clock_portal_scan_state(bool scanning, esp_err_t error);
