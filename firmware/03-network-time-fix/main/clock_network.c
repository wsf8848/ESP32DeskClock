// Wi-Fi/NTP/HTTPS都在后台任务，凭据只通过USB配置并存入NVS，不写源码/日志。
#include "clock_network.h"
#include "board_display.h"
#include "clock_model.h"
#include "clock_weather.h"
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_sntp.h"
#include "esp_wifi.h"
#include "lwip/netdb.h"
#include "lwip/inet.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "lwip/sockets.h"
#include <sys/time.h>
#include <unistd.h>
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define ONLINE 1
#define TIME_SYNCED 2
#define RTC_PENDING 4
#define HTTP_CAP 24576
static EventGroupHandle_t events;
static QueueHandle_t commands;
static bool wifi_ready, sntp_ready;
typedef struct {
    char ssid[33], password[65], city[64], tz[64];
    double lat, lon;
    bool located;
} settings_t;
typedef struct {
    int type;
    settings_t settings;
} request_t;
static settings_t cfg;
static const char *time_servers[] = {"ntp1.aliyun.com", "time.windows.com", "pool.ntp.org"};
static unsigned time_round;
static bool dns_probe(const char *host) {
    struct addrinfo hint = {.ai_family=AF_INET,.ai_socktype=SOCK_DGRAM};
    struct addrinfo *answer = NULL;
    int result = getaddrinfo(host,NULL,&hint,&answer);
    if (result || !answer) { ESP_LOGW("NET", "DNS %s failed code=%d",host,result); return false; }
    char ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET,&((struct sockaddr_in *)answer->ai_addr)->sin_addr,ip,sizeof ip);
    ESP_LOGI("NET", "DNS %s -> %s",host,ip);freeaddrinfo(answer);return true;
}
// 独立UDP探针：使用新临时端口；校验回显与协议字段，避免把任意数据当网络时间。
static uint32_t read_be32(const uint8_t *p) {
    return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];
}
static bool ntp_udp_query(const char *host) {
    struct addrinfo hint={.ai_family=AF_INET,.ai_socktype=SOCK_DGRAM}, *address=NULL;
    int result=getaddrinfo(host,"123",&hint,&address);
    if(result || !address) { ESP_LOGW("NET","NTP UDP DNS failed=%d",result);return false; }
    int sock=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    if(sock<0) {freeaddrinfo(address);return false;}
    struct timeval timeout={.tv_sec=3};setsockopt(sock,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof timeout);
    if(connect(sock,address->ai_addr,address->ai_addrlen)<0) {close(sock);freeaddrinfo(address);return false;}
    freeaddrinfo(address);
    uint8_t request[48]={0},reply[512];request[0]=0x23;
    esp_fill_random(request+40,8);
    int64_t start=esp_timer_get_time();
    int sent=send(sock,request,sizeof request,0);
    int count=sent==sizeof request?recv(sock,reply,sizeof reply,0):-1;
    int err=errno;int64_t elapsed=esp_timer_get_time()-start;close(sock);
    if(count<48) {ESP_LOGW("NET","NTP UDP %s reply=%d errno=%d rtt_ms=%lld",host,count,err,(long long)(elapsed/1000));return false;}
    unsigned version=(reply[0]>>3)&7, mode=reply[0]&7, leap=reply[0]>>6;
    bool echo=memcmp(reply+24,request+40,8)==0;
    uint32_t seconds=read_be32(reply+40),fraction=read_be32(reply+44);
    int64_t unix_seconds=(int64_t)seconds-2208988800LL;
    if(version<3 || mode!=4 || leap==3 || reply[1]<1 || reply[1]>15 || !echo || unix_seconds<1704067200LL || unix_seconds>2082758400LL || elapsed>4000000) {
        ESP_LOGW("NET","NTP UDP rejected %s mode=%u version=%u leap=%u stratum=%u echo=%d",host,mode,version,leap,reply[1],echo);return false;
    }
    int64_t usec=(int64_t)(((uint64_t)fraction*1000000ULL)>>32)+elapsed/2;
    struct timeval tv={.tv_sec=unix_seconds+usec/1000000,.tv_usec=usec%1000000};
    if(settimeofday(&tv,NULL)!=0)return false;
    xEventGroupSetBits(events,TIME_SYNCED|RTC_PENDING);
    ESP_LOGI("NET","NTP UDP verified %s stratum=%u epoch=%lld",host,reply[1],(long long)tv.tv_sec);
    return true;
}
static void time_restart(void) {
    if(sntp_ready)esp_sntp_stop();
    esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
    for(unsigned i=0;i<3;i++)esp_sntp_setservername(i,time_servers[(i+time_round)%3]);
    ESP_LOGI("NET", "NTP attempt %u primary=%s",time_round+1,time_servers[time_round%3]);
    dns_probe(time_servers[time_round%3]);
    esp_sntp_init();sntp_ready=true;
    ntp_udp_query(time_servers[time_round%3]);
    time_round++;
}
static void save_settings(void) {
    nvs_handle_t n;
    if (nvs_open("clockcfg", NVS_READWRITE, &n) != ESP_OK)
        return;
    nvs_set_blob(n, "settings", &cfg, sizeof cfg);
    esp_err_t e = nvs_commit(n);
    nvs_close(n);
    if (e != ESP_OK)
        ESP_LOGW("NET", "NVS save failed: %s", esp_err_to_name(e));
}
static void wifi_event(void *a, esp_event_base_t base, int32_t id, void *data) {
    (void)a;
    (void)data;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(events, ONLINE);
        clock_model_wifi(false);
    }
    if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        xEventGroupSetBits(events, ONLINE);
        clock_model_wifi(true);
        ESP_LOGI("NET", "Station IP acquired");
    }
}
static void wifi_init_once(void) {
    if (wifi_ready)
        return;
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    assert(esp_netif_create_default_wifi_sta());
    wifi_init_config_t c = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&c));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM)); // 只读写自有NVS键，不覆盖原厂Wi-Fi存储
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event, NULL));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
    wifi_ready = true;
}
static void connect_current(void) {
    if (!cfg.ssid[0])
        return;
    wifi_init_once();
    wifi_config_t c = {0};
    memcpy(c.sta.ssid, cfg.ssid, strnlen(cfg.ssid, 32));
    memcpy(c.sta.password, cfg.password, strnlen(cfg.password, 64));
    c.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    c.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    c.sta.threshold.authmode = WIFI_AUTH_OPEN;
    c.sta.pmf_cfg.capable = true;
    c.sta.pmf_cfg.required = false;
    esp_wifi_disconnect();
    esp_err_t e = esp_wifi_set_config(WIFI_IF_STA, &c);
    if (e == ESP_OK)
        e = esp_wifi_connect();
    memset(&c, 0, sizeof c);
    if (e != ESP_OK)
        ESP_LOGW("NET", "Connect start: %s", esp_err_to_name(e));
}
bool clock_network_online(void) {
    return events && (xEventGroupGetBits(events) & ONLINE);
}
typedef struct {
    char *body;
    size_t used;
    bool overflow;
} response_t;
static esp_err_t http_event(esp_http_client_event_t *e) {
    response_t *r = e->user_data;
    if (e->event_id == HTTP_EVENT_ON_DATA && e->data_len > 0) {
        if (r->used + (size_t)e->data_len >= HTTP_CAP) {
            r->overflow = true;
            return ESP_FAIL;
        }
        memcpy(r->body + r->used, e->data, e->data_len);
        r->used += e->data_len;
        r->body[r->used] = 0;
    }
    return ESP_OK;
}
static bool fetch_weather(void) {
    if (!cfg.located || !clock_network_online() || time(NULL) < 1704067200)
        return false;
    char *body = heap_caps_calloc(1, HTTP_CAP, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!body)
        return false;
    char url[512];
    snprintf(url, sizeof url,
             "https://api.open-meteo.com/v1/"
             "forecast?latitude=%.6f&longitude=%.6f&current=temperature_2m,relative_humidity_2m,weather_code&"
             "daily=temperature_2m_max,temperature_2m_min&forecast_days=1&timezone=auto",
             cfg.lat, cfg.lon);
    response_t r = {.body = body};
    esp_http_client_config_t h = {.url = url,
                                  .timeout_ms = 12000,
                                  .crt_bundle_attach = esp_crt_bundle_attach,
                                  .event_handler = http_event,
                                  .user_data = &r,
                                  .buffer_size = 2048,
                                  .buffer_size_tx = 1024};
    esp_http_client_handle_t c = esp_http_client_init(&h);
    bool ok = false;
    if (c) {
        esp_err_t e = esp_http_client_perform(c);
        clock_weather_t w;
        ok = e == ESP_OK && esp_http_client_get_status_code(c) == 200 && !r.overflow &&
             clock_weather_parse(body, &w);
        ESP_LOGI("NET", "Weather HTTPS result=%s status=%d bytes=%u parse=%d",esp_err_to_name(e),esp_http_client_get_status_code(c),(unsigned)r.used,ok);
        if (ok)
            clock_model_weather(w.temperature, w.humidity, w.low, w.high, w.code);
        esp_http_client_cleanup(c);
    }
    free(body);
    if (!ok)
        clock_model_weather_failed();
    return ok;
}
static void ntp_sync_callback(struct timeval *tv) {
    (void)tv;
    xEventGroupSetBits(events, TIME_SYNCED | RTC_PENDING);
    ESP_LOGI("NET", "NTP sync received epoch=%lld", (long long)tv->tv_sec);
}
bool clock_network_time_synced(void) {
    return events && (xEventGroupGetBits(events) & TIME_SYNCED);
}
static void worker(void *arg) {
    (void)arg;
    bool active = false, refresh = true;
    unsigned retry = 5;
    TickType_t next_retry = 0, next_weather = 0, next_time = 0;
    request_t req;
    while (1) {
        if (xQueueReceive(commands, &req, pdMS_TO_TICKS(500)) == pdTRUE) {
            if (req.type == 1) {
                active = true;
                connect_current();
                next_retry = xTaskGetTickCount() + pdMS_TO_TICKS(15000);
            }
            if (req.type == 2) {
                memcpy(cfg.ssid, req.settings.ssid, sizeof cfg.ssid);
                memcpy(cfg.password, req.settings.password, sizeof cfg.password);
                save_settings();
                active = true;
                connect_current();
                next_retry = xTaskGetTickCount() + pdMS_TO_TICKS(15000);
                retry = 5;
            }
            if (req.type == 3) {
                memcpy(cfg.city, req.settings.city, sizeof cfg.city);
                memcpy(cfg.tz, req.settings.tz, sizeof cfg.tz);
                cfg.lat = req.settings.lat;
                cfg.lon = req.settings.lon;
                cfg.located = true;
                save_settings();
                setenv("TZ", cfg.tz, 1);
                tzset();
                clock_model_city(cfg.city);
                refresh = true;
            }
            if (req.type == 4)
                refresh = true;
            memset(&req, 0, sizeof req);
        }
        if (!active)
            continue;
        TickType_t now = xTaskGetTickCount();
        if (!clock_network_online()) {
            if ((int32_t)(now - next_retry) >= 0) {
                if (wifi_ready)
                    esp_wifi_connect();
                else
                    connect_current();
                next_retry = now + pdMS_TO_TICKS(retry * 1000);
                if (retry < 60)
                    retry = retry * 2 > 60 ? 60 : retry * 2;
            }
            continue;
        }
        retry = 5;
        if (!sntp_ready || (!clock_network_time_synced() && (int32_t)(now-next_time)>=0)) {
            esp_sntp_set_time_sync_notification_cb(ntp_sync_callback);
            time_restart();
            next_time=xTaskGetTickCount()+pdMS_TO_TICKS(30000);
        }
        time_t t = time(NULL);
        if (xEventGroupGetBits(events) & RTC_PENDING) {
            board_rtc_save();
            xEventGroupClearBits(events, RTC_PENDING);
        }
        if (t >= 1704067200 && (refresh || (int32_t)(now - next_weather) >= 0)) {
            bool ok = fetch_weather();
            refresh = false;
            next_weather = xTaskGetTickCount() + pdMS_TO_TICKS(ok ? 900000 : 60000);
        }
    }
}
void clock_network_init(void) {
    // 不因NVS版本/空间异常执行erase，交给用户备份后处理。
    ESP_ERROR_CHECK(nvs_flash_init());
    memset(&cfg, 0, sizeof cfg);
    strcpy(cfg.tz, "CST-8");
    nvs_handle_t n;
    if (nvs_open("clockcfg", NVS_READONLY, &n) == ESP_OK) {
        size_t len = sizeof cfg;
        settings_t saved = {0};
        if (nvs_get_blob(n, "settings", &saved, &len) == ESP_OK && len == sizeof saved &&
            memchr(saved.ssid, 0, sizeof saved.ssid) && memchr(saved.password, 0, sizeof saved.password) &&
            memchr(saved.city, 0, sizeof saved.city) && memchr(saved.tz, 0, sizeof saved.tz) && saved.tz[0] &&
            isfinite(saved.lat) && isfinite(saved.lon) && fabs(saved.lat) <= 90 && fabs(saved.lon) <= 180)
            cfg = saved;
        nvs_close(n);
        memset(&saved, 0, sizeof saved);
    }
    setenv("TZ", cfg.tz, 1);
    tzset();
    clock_model_city(cfg.located ? cfg.city : "未知");
    events = xEventGroupCreate();
    commands = xQueueCreate(4, sizeof(request_t));
    assert(events && commands);
    ESP_ERROR_CHECK(xTaskCreate(worker, "clock_network", 12288, NULL, 3, NULL) == pdPASS ? ESP_OK
                                                                                         : ESP_ERR_NO_MEM);
}
void clock_network_start(void) {
    request_t r = {.type = 1};
    xQueueSend(commands, &r, 0);
}
esp_err_t clock_network_config(const char *ssid, const char *pass) {
    size_t sl = strlen(ssid), pl = strlen(pass);
    if (sl < 1 || sl > 32 || pl > 63 || (pl > 0 && pl < 8))
        return ESP_ERR_INVALID_ARG;
    request_t r = {.type = 2};
    memcpy(r.settings.ssid, ssid, sl + 1);
    memcpy(r.settings.password, pass, pl + 1);
    bool ok = xQueueSend(commands, &r, 0) == pdTRUE;
    memset(&r, 0, sizeof r);
    return ok ? ESP_OK : ESP_ERR_TIMEOUT;
}
esp_err_t clock_network_city(const char *name, double lat, double lon, const char *tz) {
    size_t nl = strlen(name), tl = strlen(tz);
    if (!nl || nl >= 64 || !tl || tl >= 64 || !isfinite(lat) || !isfinite(lon) || fabs(lat) > 90 ||
        fabs(lon) > 180)
        return ESP_ERR_INVALID_ARG;
    // POSIX TZ字符串，不接收路径或控制字符。
    for (size_t i = 0; i < tl; i++)
        if (!((tz[i] >= 'A' && tz[i] <= 'Z') || (tz[i] >= 'a' && tz[i] <= 'z') ||
              (tz[i] >= '0' && tz[i] <= '9') || strchr("+-:,./<>", tz[i])))
            return ESP_ERR_INVALID_ARG;
    request_t r = {.type = 3};
    memcpy(r.settings.city, name, nl + 1);
    memcpy(r.settings.tz, tz, tl + 1);
    r.settings.lat = lat;
    r.settings.lon = lon;
    return xQueueSend(commands, &r, 0) == pdTRUE ? ESP_OK : ESP_ERR_TIMEOUT;
}
void clock_network_refresh(void) {
    request_t r = {.type = 4};
    xQueueSend(commands, &r, 0);
}
