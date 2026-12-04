#pragma once
#include <stdbool.h>
#include "esp_err.h"
void clock_network_init(void);
void clock_network_start(void);
esp_err_t clock_network_config(const char *ssid,const char *password);
esp_err_t clock_network_city(const char *name,double lat,double lon,const char *tz);
void clock_network_refresh(void);
bool clock_network_online(void);
