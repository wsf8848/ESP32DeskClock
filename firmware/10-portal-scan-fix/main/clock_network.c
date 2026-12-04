// Wi-Fi/NTP/HTTPS都在后台任务，凭据只通过USB配置并存入NVS，不写源码/日志。
#include "clock_network.h"
#include "clock_portal.h"
#include "clock_ui.h"
#include "board_display.h"
#include "clock_location.h"
#include "clock_model.h"
#include "clock_timeparse.h"
#include "clock_weather.h"
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "esp_sntp.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "lwip/inet.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"
#include "nvs.h"
#include "nvs_flash.h"
#include <fcntl.h>
#include <stdatomic.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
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
  int64_t epoch;
  bool enabled;
  settings_t settings;
} request_t;
static settings_t cfg, previous_cfg;
static bool provision_pending;
static TickType_t provision_deadline;
static _Atomic bool config_reserved, scan_reserved;
static _Atomic bool scan_running;
static _Atomic int scan_completed;
static TickType_t scan_deadline;
static bool scan_requested;
static bool auto_city = true, ip_location_valid;
static clock_location_t ip_location;
static portMUX_TYPE diag_lock = portMUX_INITIALIZER_UNLOCKED;
static clock_network_diag_t diagnostics = {.auto_city = true,
                                           .save_result = ESP_ERR_NOT_FOUND};
static _Atomic bool usb_time;
static _Atomic bool http_time;
void clock_network_diag(clock_network_diag_t *out) {
  portENTER_CRITICAL(&diag_lock);
  *out = diagnostics;
  portEXIT_CRITICAL(&diag_lock);
}
static void record_save(esp_err_t result) {
  portENTER_CRITICAL(&diag_lock);
  diagnostics.save_result = result;
  diagnostics.wifi_saved = result == ESP_OK;
  portEXIT_CRITICAL(&diag_lock);
}
const char *clock_network_time_source(void) {
  if (clock_network_time_synced())
    return "ntp";
  return http_time                  ? "http_date"
         : usb_time                 ? "usb"
         : time(NULL) >= 1704067200 ? "rtc"
                                    : "unsynchronized";
}

static const char *time_servers[] = {"ntp1.aliyun.com", "time.windows.com",
                                     "pool.ntp.org"};
static unsigned time_round;
static bool dns_probe(const char *host) {
  struct addrinfo hint = {.ai_family = AF_INET, .ai_socktype = SOCK_DGRAM};
  struct addrinfo *answer = NULL;
  int result = getaddrinfo(host, NULL, &hint, &answer);
  if (result || !answer) {
    ESP_LOGW("NET", "DNS %s failed code=%d", host, result);
    return false;
  }
  char ip[INET_ADDRSTRLEN];
  inet_ntop(AF_INET, &((struct sockaddr_in *)answer->ai_addr)->sin_addr, ip,
            sizeof ip);
  ESP_LOGI("NET", "DNS %s -> %s", host, ip);
  freeaddrinfo(answer);
  return true;
}
// 独立UDP探针：使用新临时端口；校验回显与协议字段，避免把任意数据当网络时间。
static uint32_t read_be32(const uint8_t *p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
         ((uint32_t)p[2] << 8) | p[3];
}
static bool ntp_udp_query(const char *host) {
  struct addrinfo hint = {.ai_family = AF_INET, .ai_socktype = SOCK_DGRAM},
                  *address = NULL;
  int result = getaddrinfo(host, "123", &hint, &address);
  if (result || !address) {
    ESP_LOGW("NET", "NTP UDP DNS failed=%d", result);
    return false;
  }
  int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (sock < 0) {
    freeaddrinfo(address);
    return false;
  }
  struct timeval timeout = {.tv_sec = 3};
  setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
  if (connect(sock, address->ai_addr, address->ai_addrlen) < 0) {
    close(sock);
    freeaddrinfo(address);
    return false;
  }
  freeaddrinfo(address);
  uint8_t request[48] = {0}, reply[512];
  request[0] = 0x23;
  esp_fill_random(request + 40, 8);
  int64_t start = esp_timer_get_time();
  int sent = send(sock, request, sizeof request, 0);
  int count = sent == sizeof request ? recv(sock, reply, sizeof reply, 0) : -1;
  int err = errno;
  int64_t elapsed = esp_timer_get_time() - start;
  close(sock);
  if (count < 48) {
    ESP_LOGW("NET", "NTP UDP %s reply=%d errno=%d rtt_ms=%lld", host, count,
             err, (long long)(elapsed / 1000));
    return false;
  }
  unsigned version = (reply[0] >> 3) & 7, mode = reply[0] & 7,
           leap = reply[0] >> 6;
  bool echo = memcmp(reply + 24, request + 40, 8) == 0;
  uint32_t seconds = read_be32(reply + 40), fraction = read_be32(reply + 44);
  int64_t unix_seconds = (int64_t)seconds - 2208988800LL;
  if (version < 3 || mode != 4 || leap == 3 || reply[1] < 1 || reply[1] > 15 ||
      !echo || unix_seconds < 1704067200LL || unix_seconds > 2082758400LL ||
      elapsed > 4000000) {
    ESP_LOGW(
        "NET",
        "NTP UDP rejected %s mode=%u version=%u leap=%u stratum=%u echo=%d",
        host, mode, version, leap, reply[1], echo);
    return false;
  }
  int64_t usec =
      (int64_t)(((uint64_t)fraction * 1000000ULL) >> 32) + elapsed / 2;
  struct timeval tv = {.tv_sec = unix_seconds + usec / 1000000,
                       .tv_usec = usec % 1000000};
  if (settimeofday(&tv, NULL) != 0)
    return false;
  xEventGroupSetBits(events, TIME_SYNCED | RTC_PENDING);
  ESP_LOGI("NET", "NTP UDP verified %s stratum=%u epoch=%lld", host, reply[1],
           (long long)tv.tv_sec);
  return true;
}
static void time_restart(void) {
  if (sntp_ready)
    esp_sntp_stop();
  esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
  for (unsigned i = 0; i < 3; i++)
    esp_sntp_setservername(i, time_servers[(i + time_round) % 3]);
  ESP_LOGI("NET", "NTP attempt %u primary=%s", time_round + 1,
           time_servers[time_round % 3]);
  dns_probe(time_servers[time_round % 3]);
  esp_sntp_init();
  sntp_ready = true;
  ntp_udp_query(time_servers[time_round % 3]);
  time_round++;
}
// 验证commit与回读，不把“队列接受”当永久保存成功；保留原blob布局兼容升级。
static esp_err_t save_settings(void) {
  nvs_handle_t n;
  esp_err_t e = nvs_open("clockcfg", NVS_READWRITE, &n);
  if (e != ESP_OK) {
    return e;
  }
  e = nvs_set_blob(n, "settings", &cfg, sizeof cfg);
  if (e == ESP_OK)
    e = nvs_set_u8(n, "auto_city", auto_city);
  if (e == ESP_OK)
    e = nvs_commit(n);
  if (e == ESP_OK) {
    settings_t verify = {0};
    size_t len = sizeof verify;
    e = nvs_get_blob(n, "settings", &verify, &len);
    if (e == ESP_OK && (len != sizeof cfg || memcmp(&verify, &cfg, sizeof cfg)))
      e = ESP_FAIL;
    memset(&verify, 0, sizeof verify);
  }
  nvs_close(n);
  portENTER_CRITICAL(&diag_lock);
  diagnostics.wifi_saved = (e == ESP_OK && cfg.ssid[0]);
  portEXIT_CRITICAL(&diag_lock);
  return e;
}
static void wifi_event(void *a, esp_event_base_t base, int32_t id, void *data) {
  (void)a;
  (void)data;
  if (base == WIFI_EVENT && id == WIFI_EVENT_SCAN_DONE) {
    const wifi_event_sta_scan_done_t *done=data;
    // sys_evt小栈只投递状态，大列表由network worker读取。
    scan_completed=done&&done->status==0?1:2;
  }
  if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
    xEventGroupClearBits(events, ONLINE);
    clock_model_wifi(false);
  }
  if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
    xEventGroupSetBits(events, ONLINE);
    clock_model_wifi(true);
    clock_portal_station_changed();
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
  clock_portal_init();
  ESP_ERROR_CHECK(esp_wifi_set_storage(
      WIFI_STORAGE_RAM)); // 只读写自有NVS键，不覆盖原厂Wi-Fi存储
  ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                             wifi_event, NULL));
  ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                             wifi_event, NULL));
  ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
  ESP_ERROR_CHECK(esp_wifi_start());
  ESP_ERROR_CHECK(esp_wifi_set_ps(
      WIFI_PS_NONE)); // USB桌面供电，禁用站点省电以验证AP大包兼容性。
  wifi_ready = true;
}
static void connect_current(void) {
  wifi_init_once();
  if (!cfg.ssid[0])
    return;
  wifi_config_t c = {0};
  memcpy(c.sta.ssid, cfg.ssid, strnlen(cfg.ssid, 32));
  memcpy(c.sta.password, cfg.password, strnlen(cfg.password, 64));
  c.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
  c.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
  c.sta.threshold.authmode = WIFI_AUTH_OPEN;
  c.sta.pmf_cfg.capable = true;
  c.sta.pmf_cfg.required = false;
  xEventGroupClearBits(events,ONLINE);clock_model_wifi(false);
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
static char *https_get(const char *url) {
  char *body =
      heap_caps_calloc(1, HTTP_CAP, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!body)
    return NULL;
  response_t r = {.body = body};
  esp_http_client_config_t h = {.url = url,
                                .addr_type = HTTP_ADDR_TYPE_INET,
                                .timeout_ms = 12000,
                                .crt_bundle_attach = esp_crt_bundle_attach,
                                .event_handler = http_event,
                                .user_data = &r,
                                .buffer_size = 2048,
                                .buffer_size_tx = 1024,
                                .disable_auto_redirect = true};
  esp_http_client_handle_t c = esp_http_client_init(&h);
  bool ok = false;
  if (c) {
    esp_err_t e = esp_http_client_perform(c);
    int status = esp_http_client_get_status_code(c);
    ok = e == ESP_OK && status == 200 && !r.overflow;
    ESP_LOGI("NET", "HTTPS result=%s status=%d bytes=%u", esp_err_to_name(e),
             status, (unsigned)r.used);
    if (e != ESP_OK) {
      int code = 0, flags = 0;
      esp_err_t detail =
          esp_http_client_get_and_clear_last_tls_error(c, &code, &flags);
      ESP_LOGW("NET", "TLS diagnostics result=%s code=%d flags=%d",
               esp_err_to_name(detail), code, flags);
    }
    esp_http_client_cleanup(c);
  }
  if (!ok) {
    free(body);
    return NULL;
  }
  return body;
}
static bool fetch_ip_location(void) {
  char *body = https_get("https://ipwho.is/?lang=zh-CN");
  clock_location_t found = {0};
  bool ok = body && clock_location_parse(body, &found);
  free(body);
  portENTER_CRITICAL(&diag_lock);
  diagnostics.location_error = ok ? ESP_OK : ESP_FAIL;
  portEXIT_CRITICAL(&diag_lock);
  if (!ok)
    return false;
  bool changed = !ip_location_valid || strcmp(found.city, ip_location.city) ||
                 fabs(found.lat - ip_location.lat) > 0.01 ||
                 fabs(found.lon - ip_location.lon) > 0.01;
  ip_location = found;
  ip_location_valid = true;
  char tz[48];
  int west = -found.utc_offset;
  unsigned a = west < 0 ? -west : west;
  snprintf(tz, sizeof tz, "LOC%s%u:%02u:%02u", west < 0 ? "-" : "", a / 3600,
           (a % 3600) / 60, a % 60);
  setenv("TZ", tz, 1);
  tzset();
  clock_model_city(found.city);
  if (changed)
    clock_model_clear_weather();
  portENTER_CRITICAL(&diag_lock);
  diagnostics.ip_location_valid = true;
  diagnostics.location_successes++;
  portEXIT_CRITICAL(&diag_lock);
  ESP_LOGI("NET",
           "IP city resolved; approximate public egress location, not GPS");
  return true;
}
static void probe_tcp(const char *host, const char *port) {
  struct addrinfo hints = {.ai_family = AF_INET, .ai_socktype = SOCK_STREAM},
                  *address = NULL;
  int dns = getaddrinfo(host, port, &hints, &address);
  if (dns || !address) {
    ESP_LOGW("PROBE", "%s:%s DNS=%d", host, port, dns);
    return;
  }
  int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (fd < 0) {
    freeaddrinfo(address);
    return;
  }
  fcntl(fd, F_SETFL, O_NONBLOCK);
  int result = connect(fd, address->ai_addr, address->ai_addrlen);
  int error = errno;
  freeaddrinfo(address);
  if (result < 0 && error == EINPROGRESS) {
    fd_set write_set;
    FD_ZERO(&write_set);
    FD_SET(fd, &write_set);
    struct timeval timeout = {.tv_sec = 2};
    result = select(fd + 1, NULL, &write_set, NULL, &timeout);
    if (result > 0) {
      socklen_t len = sizeof error;
      getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &len);
    } else
      error = result == 0 ? ETIMEDOUT : errno;
  } else if (result == 0)
    error = 0;
  close(fd);
  ESP_LOGI("PROBE", "%s:%s TCP=%s errno=%d", host, port,
           error == 0 ? "connected" : "failed", error);
}
// 仅诊断当前默认网关与公共HTTP，不记录响应正文/私密信息。
static void probe_raw_http(const char *host) {
  struct addrinfo hints = {.ai_family=AF_INET,.ai_socktype=SOCK_STREAM}, *a=NULL;
  if (getaddrinfo(host,"80",&hints,&a) || !a) return;
  int fd=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
  if(fd<0) {freeaddrinfo(a);return;}
  struct timeval timeout={.tv_sec=4};
  setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof timeout);
  setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&timeout,sizeof timeout);
  int conn=connect(fd,a->ai_addr,a->ai_addrlen);freeaddrinfo(a);
  int sent=-1,received=-1,err=errno;
  if(conn==0) {
    char req[256];int n=snprintf(req,sizeof req,"GET / HTTP/1.0\r\nHost: %s\r\nConnection: close\r\n\r\n",host);
    sent=send(fd,req,n,0);char buf[256];received=recv(fd,buf,sizeof buf,0);err=errno;
  }
  close(fd);
  ESP_LOGI("PROBE","Raw HTTP host=%s conn=%d sent=%d recv=%d errno=%d",host,conn,sent,received,err);
}

static void probe_http(const char *url);
static void network_probe(void) {
  esp_netif_ip_info_t info;
  esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
  if (netif && esp_netif_get_ip_info(netif, &info) == ESP_OK) {
    char gateway[16];
    snprintf(gateway, sizeof gateway, IPSTR, IP2STR(&info.gw));
    probe_tcp(gateway, "80");
    probe_raw_http(gateway);
  }
  probe_tcp("www.baidu.com", "80");
  probe_raw_http("www.baidu.com");
  probe_tcp("ipwho.is", "443");
  probe_tcp("api.open-meteo.com", "443");
  probe_http("http://www.baidu.com/");
  probe_http("https://www.baidu.com/");
}
typedef struct {
  int64_t date;
  bool got_date;
} time_response_t;
static esp_err_t time_header(esp_http_client_event_t *event) {
  time_response_t *r = event->user_data;
  if (event->event_id == HTTP_EVENT_ON_HEADER && event->header_key &&
      event->header_value && !strcasecmp(event->header_key, "Date"))
    r->got_date = clock_parse_http_date(event->header_value, &r->date);
  return ESP_OK;
}
static bool date_from_server(const char *url, int64_t *epoch) {
  time_response_t r = {0};
  esp_http_client_config_t c = {.url = url,
                                .addr_type = HTTP_ADDR_TYPE_INET,
                                .timeout_ms = 5000,
                                .event_handler = time_header,
                                .user_data = &r,
                                .disable_auto_redirect = true,
                                .buffer_size = 512,
                                .buffer_size_tx = 512};
  esp_http_client_handle_t h = esp_http_client_init(&c);
  if (!h)
    return false;
  int64_t begin = esp_timer_get_time();
  esp_err_t e = esp_http_client_open(h, 0);
  if (e == ESP_OK) {
    int64_t headers = esp_http_client_fetch_headers(h);
    ESP_LOGI("NET", "HTTP Date headers result=%lld status=%d", (long long)headers, esp_http_client_get_status_code(h));
    if (headers < 0) r.got_date = false;
    int status = esp_http_client_get_status_code(h);
    if (status < 200 || status >= 400)
      r.got_date = false;
  }
  int64_t elapsed = esp_timer_get_time() - begin;
  esp_http_client_cleanup(h);
  bool ok = e == ESP_OK && r.got_date && elapsed < 6000000;
  ESP_LOGI("NET", "HTTP Date bootstrap e=%s valid=%d rtt_ms=%lld",
           esp_err_to_name(e), ok, (long long)(elapsed / 1000));
  if (ok)
    *epoch = r.date + elapsed / 2000000;
  return ok;
}
static bool network_date_bootstrap(void) {
  // HTTP时间与普通NTP一样不认证，仅用于桌面时钟。两独立站点需一致，不作NTP成功证据。
  int64_t a = 0, b = 0;
  bool first = date_from_server("http://www.baidu.com/", &a);
  bool second = date_from_server("http://www.qq.com/", &b);
  if (!first || !second || llabs(a - b) > 60) {
    ESP_LOGW("NET", "HTTP Date sources missing or inconsistent");
    return false;
  }
  struct timeval tv = {.tv_sec = b};
  if (settimeofday(&tv, NULL) != 0)
    return false;
  http_time = true;
  board_rtc_save();
  ESP_LOGI("NET", "Clock bootstrapped by agreeing HTTP Date sources; NOT NTP");
  return true;
}
static void probe_http(const char *url) {
  char *body = https_get(url);
  ESP_LOGI("PROBE", "HTTP payload test %s body_received=%d", url, body != NULL);
  free(body);
}
static bool fetch_weather(void) {
  if (!(auto_city ? ip_location_valid || cfg.located : cfg.located) ||
      !clock_network_online() || time(NULL) < 1704067200)
    return false;
  char *body =
      heap_caps_calloc(1, HTTP_CAP, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!body)
    return false;
  char url[512];
  snprintf(url, sizeof url,
           "https://api.open-meteo.com/v1/"
           "forecast?latitude=%.6f&longitude=%.6f&current=temperature_2m,"
           "relative_humidity_2m,weather_code&"
           "daily=temperature_2m_max,temperature_2m_min&forecast_days=1&"
           "timezone=auto",
           auto_city && ip_location_valid ? ip_location.lat : cfg.lat,
           auto_city && ip_location_valid ? ip_location.lon : cfg.lon);
  response_t r = {.body = body};
  esp_http_client_config_t h = {.url = url,
                                .addr_type = HTTP_ADDR_TYPE_INET,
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
    ok = e == ESP_OK && esp_http_client_get_status_code(c) == 200 &&
         !r.overflow && clock_weather_parse(body, &w);
    ESP_LOGI("NET", "Weather HTTPS result=%s status=%d bytes=%u parse=%d",
             esp_err_to_name(e), esp_http_client_get_status_code(c),
             (unsigned)r.used, ok);
    if (ok) {
      clock_model_weather(w.temperature, w.humidity, w.low, w.high, w.code);
      portENTER_CRITICAL(&diag_lock);diagnostics.weather_successes++;diagnostics.last_weather_ms=esp_timer_get_time()/1000;portEXIT_CRITICAL(&diag_lock);
    }
    if (e != ESP_OK) {
      int code = 0, flags = 0;
      esp_err_t detail =
          esp_http_client_get_and_clear_last_tls_error(c, &code, &flags);
      ESP_LOGW("NET", "Weather TLS diagnostics result=%s code=%d flags=%d",
               esp_err_to_name(detail), code, flags);
    }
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
  TickType_t next_retry = 0, next_weather = 0, next_time = 0, next_location = 0,
             next_date = 0;
  bool was_online = false;
  request_t req;
  while (1) {
    if (xQueueReceive(commands, &req, pdMS_TO_TICKS(500)) == pdTRUE) {
      if (req.type == 1) {
        active = true;
        connect_current();
        // 无历史Wi-Fi立即开放板端AP门户，手机直接连接；无需电脑工具。
        if(!cfg.ssid[0]) {clock_portal_apply(true);clock_ui_set_page(2);}
        next_retry = xTaskGetTickCount() + pdMS_TO_TICKS(15000);
      }
      if (req.type == 2) {
        if(scan_reserved){esp_wifi_scan_stop();scan_reserved=false;scan_running=false;clock_portal_scan_state(false,ESP_OK);}
        ip_location_valid=false;clock_model_clear_weather();
        portENTER_CRITICAL(&diag_lock);diagnostics.ip_location_valid=false;portEXIT_CRITICAL(&diag_lock);
        previous_cfg = cfg;
        provision_pending=true;provision_deadline=xTaskGetTickCount()+pdMS_TO_TICKS(40000);
        portENTER_CRITICAL(&diag_lock);diagnostics.provision_pending=true;diagnostics.save_result=ESP_ERR_NOT_FINISHED;portEXIT_CRITICAL(&diag_lock);
        memcpy(cfg.ssid, req.settings.ssid, sizeof cfg.ssid);
        memcpy(cfg.password, req.settings.password, sizeof cfg.password);
        // 仅成功获取新网络IP后写NVS；错误密码不覆盖历史成功记录。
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
        setenv("TZ", cfg.tz, 1);
        tzset();
        auto_city = false;
        ip_location_valid = false;
        portENTER_CRITICAL(&diag_lock);
        diagnostics.auto_city = false;
        diagnostics.ip_location_valid = false;
        portEXIT_CRITICAL(&diag_lock);
        save_settings();
        clock_model_clear_weather();
        clock_model_city(cfg.city);
        refresh = true;
      }
      if (req.type == 4) {
        refresh = true;
        next_location = 0;
      }
      if (req.type == 5) { // 一键保存当前已关联的站点，不重新索要密码。
        wifi_ap_record_t ap = {0};
        wifi_config_t current = {0};
        esp_err_t e = esp_wifi_sta_get_ap_info(&ap);
        if (e == ESP_OK)
          e = esp_wifi_get_config(WIFI_IF_STA, &current);
        if (e == ESP_OK && memcmp(ap.ssid, current.sta.ssid, 32) == 0) {
          memset(cfg.ssid, 0, sizeof cfg.ssid);
          memcpy(cfg.ssid, current.sta.ssid, 32);
          memset(cfg.password, 0, sizeof cfg.password);
          memcpy(cfg.password, current.sta.password, 64);
          record_save(save_settings());
        } else
          record_save(e == ESP_OK ? ESP_FAIL : e);
        memset(&current, 0, sizeof current);
      }
      if (req.type == 6) {
        auto_city = req.enabled;
        ip_location_valid = false;
        next_location = 0;
        refresh = true;
        clock_model_clear_weather();
        portENTER_CRITICAL(&diag_lock);
        diagnostics.auto_city = auto_city;
        diagnostics.ip_location_valid = false;
        portEXIT_CRITICAL(&diag_lock);
        if (!auto_city) {
          setenv("TZ", cfg.tz, 1);
          tzset();
          clock_model_city(cfg.located ? cfg.city : "未知");
        }
        save_settings();
      }
      if (req.type == 7) {
        struct timeval tv = {.tv_sec = req.epoch};
        if (settimeofday(&tv, NULL) == 0) {
          usb_time = true;
          board_rtc_save();
          refresh = true;
          next_location = 0;
        }
      }

      if (req.type == 9) {
        // 暂态诊断：关闭11n聚合路径，下一次启动恢复默认；不改变NVS凭据。
        esp_err_t e=esp_wifi_set_protocol(WIFI_IF_STA, req.enabled ?
            (WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G) :
            (WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G | WIFI_PROTOCOL_11N));
        ESP_LOGI("PROBE", "Wi-Fi BG-only=%d result=%s", req.enabled, esp_err_to_name(e));
        esp_wifi_disconnect();esp_wifi_connect();
        next_time=0;next_date=0;next_location=0;refresh=true;
      }
      if(req.type==11) {
        scan_requested=true;
        clock_portal_scan_state(true,ESP_OK);
        scan_deadline=xTaskGetTickCount()+pdMS_TO_TICKS(15000);
        scan_running=false;
        // 重连中驱动拒绝扫描；先停止本次STA尝试，但不拆掉手机AP。
        if(!clock_network_online())esp_wifi_disconnect();
      }
      if (req.type == 10) {wifi_init_once();clock_portal_apply(req.enabled);}
      if (req.type == 8)
        network_probe();
      memset(&req, 0, sizeof req);
    }
    if (!active)
      continue;
    TickType_t now = xTaskGetTickCount();
    if(provision_pending) {
      esp_err_t result=ESP_ERR_NOT_FINISHED;
      wifi_ap_record_t connected_ap={0};
      bool correct_ap=clock_network_online()&&esp_wifi_sta_get_ap_info(&connected_ap)==ESP_OK&&memcmp(connected_ap.ssid,cfg.ssid,32)==0;
      if(correct_ap) {
        result=save_settings();
        if(result==ESP_OK)clock_ui_set_page(0);
      } else if((int32_t)(now-provision_deadline)>=0) result=ESP_ERR_TIMEOUT;
      if(result!=ESP_ERR_NOT_FINISHED) {
        if(result!=ESP_OK){cfg=previous_cfg;connect_current();}
        memset(&previous_cfg,0,sizeof previous_cfg);provision_pending=false;config_reserved=false;
        portENTER_CRITICAL(&diag_lock);diagnostics.provision_pending=false;diagnostics.save_result=result;portEXIT_CRITICAL(&diag_lock);
        refresh=true;next_location=0;next_time=0;next_date=0;
      }
    }
    int scan_result=atomic_exchange(&scan_completed,0);
    if(scan_result) {
      if(scan_result==1)clock_portal_scan_done();
      else clock_portal_scan_state(false,ESP_FAIL);
      scan_running=false;scan_reserved=false;scan_requested=false;
    }
    clock_portal_maintain(provision_pending);
    if(scan_reserved&&scan_requested) {
      if((int32_t)(now-scan_deadline)>=0) {
        esp_wifi_scan_stop();scan_running=false;scan_reserved=false;scan_requested=false;
        clock_portal_scan_state(false,ESP_ERR_TIMEOUT);ESP_LOGW("PORTAL","Scan timeout");
      }else if(!scan_running) {
        wifi_scan_config_t scan={.show_hidden=true,.scan_type=WIFI_SCAN_TYPE_ACTIVE};
        scan.scan_time.active.min=60;scan.scan_time.active.max=120;
        esp_err_t e=esp_wifi_scan_start(&scan,false);
        if(e==ESP_OK){scan_running=true;ESP_LOGI("PORTAL","Scan started; reconnect paused");}
        else {clock_portal_scan_state(true,e);ESP_LOGW("PORTAL","Scan start retry: %s",esp_err_to_name(e));}
      }
      // 无论离线重试还是在线TLS任务，都不与扫描争用无线状态机。
      continue;
    }
    if(!clock_network_online()&&esp_timer_get_time()>30000000LL) {
      clock_portal_view_t pv;clock_portal_snapshot(&pv);
      static bool auto_opened=false;
      if(!auto_opened){clock_portal_apply(true);clock_ui_set_page(2);auto_opened=true;}
    }
    if (!clock_network_online()) {
      was_online = false;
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
    if (!was_online) {
      next_location = 0;
      was_online = true;
      refresh = true;
    }
    if (!sntp_ready ||
        (!clock_network_time_synced() && (int32_t)(now - next_time) >= 0)) {
      esp_sntp_set_time_sync_notification_cb(ntp_sync_callback);
      time_restart();
      next_time = xTaskGetTickCount() + pdMS_TO_TICKS(30000);
    }
    time_t t = time(NULL);
    if (t < 1704067200 && (int32_t)(now - next_date) >= 0) {
      network_date_bootstrap();
      next_date = xTaskGetTickCount() + pdMS_TO_TICKS(60000);
      t = time(NULL);
    }
    if (xEventGroupGetBits(events) & RTC_PENDING) {
      board_rtc_save();
      xEventGroupClearBits(events, RTC_PENDING);
    }
    if (auto_city && t >= 1704067200 && (int32_t)(now - next_location) >= 0) {
      bool located = fetch_ip_location();
      next_location =
          xTaskGetTickCount() + pdMS_TO_TICKS(located ? 21600000 : 60000);
      if (located)
        refresh = true;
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
    if (nvs_get_blob(n, "settings", &saved, &len) == ESP_OK &&
        len == sizeof saved && memchr(saved.ssid, 0, sizeof saved.ssid) &&
        memchr(saved.password, 0, sizeof saved.password) &&
        memchr(saved.city, 0, sizeof saved.city) &&
        memchr(saved.tz, 0, sizeof saved.tz) && saved.tz[0] &&
        isfinite(saved.lat) && isfinite(saved.lon) && fabs(saved.lat) <= 90 &&
        fabs(saved.lon) <= 180)
      cfg = saved;
    uint8_t a = 1;
    if (nvs_get_u8(n, "auto_city", &a) == ESP_OK)
      auto_city = a != 0;
    nvs_close(n);
    portENTER_CRITICAL(&diag_lock);
    diagnostics.wifi_saved = cfg.ssid[0] != 0;
    diagnostics.save_result = cfg.ssid[0] ? ESP_OK : ESP_ERR_NOT_FOUND;
    portEXIT_CRITICAL(&diag_lock);
    memset(&saved, 0, sizeof saved);
  }
  diagnostics.auto_city = auto_city;
  setenv("TZ", cfg.tz, 1);
  tzset();
  clock_model_city(cfg.located ? cfg.city : "未知");
  events = xEventGroupCreate();
  commands = xQueueCreate(8, sizeof(request_t));
  assert(events && commands);
  ESP_ERROR_CHECK(xTaskCreate(worker, "clock_network", 12288, NULL, 3, NULL) ==
                          pdPASS
                      ? ESP_OK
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
  bool expected=false;
  if(!atomic_compare_exchange_strong(&config_reserved,&expected,true))return ESP_ERR_INVALID_STATE;
  request_t r = {.type = 2};
  memcpy(r.settings.ssid, ssid, sl + 1);
  memcpy(r.settings.password, pass, pl + 1);
  bool ok = xQueueSend(commands, &r, 0) == pdTRUE;
  memset(&r, 0, sizeof r);
  if(!ok)config_reserved=false;
  return ok ? ESP_OK : ESP_ERR_TIMEOUT;
}
esp_err_t clock_network_city(const char *name, double lat, double lon,
                             const char *tz) {
  size_t nl = strlen(name), tl = strlen(tz);
  if (!nl || nl >= 64 || !tl || tl >= 64 || !isfinite(lat) || !isfinite(lon) ||
      fabs(lat) > 90 || fabs(lon) > 180)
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

esp_err_t clock_network_save_current(void) {
  if (!clock_network_online())
    return ESP_ERR_INVALID_STATE;
  request_t r = {.type = 5};
  portENTER_CRITICAL(&diag_lock);
  diagnostics.save_result = ESP_ERR_NOT_FINISHED;
  portEXIT_CRITICAL(&diag_lock);
  return xQueueSend(commands, &r, 0) == pdTRUE ? ESP_OK : ESP_ERR_TIMEOUT;
}
esp_err_t clock_network_auto_city(bool enabled) {
  request_t r = {.type = 6, .enabled = enabled};
  return xQueueSend(commands, &r, 0) == pdTRUE ? ESP_OK : ESP_ERR_TIMEOUT;
}
esp_err_t clock_network_set_usb_time(int64_t epoch) {
  if (epoch < 1704067200LL || epoch > 2082758400LL)
    return ESP_ERR_INVALID_ARG;
  request_t r = {.type = 7, .epoch = epoch};
  return xQueueSend(commands, &r, 0) == pdTRUE ? ESP_OK : ESP_ERR_TIMEOUT;
}

esp_err_t clock_network_probe(void) {
  request_t r = {.type = 8};
  return xQueueSend(commands, &r, 0) == pdTRUE ? ESP_OK : ESP_ERR_TIMEOUT;
}

esp_err_t clock_network_bg_test(bool enabled) {
 request_t r={.type=9,.enabled=enabled};
 return xQueueSend(commands,&r,0)==pdTRUE ? ESP_OK : ESP_ERR_TIMEOUT;
}

esp_err_t clock_network_portal(bool enabled) {
 request_t r={.type=10,.enabled=enabled};
 return xQueueSend(commands,&r,0)==pdTRUE ? ESP_OK : ESP_ERR_TIMEOUT;
}

esp_err_t clock_network_scan(void) {
 if(config_reserved)return ESP_ERR_INVALID_STATE;
 bool expected=false;
 if(!atomic_compare_exchange_strong(&scan_reserved,&expected,true))return ESP_OK;
 request_t r={.type=11};
 if(xQueueSend(commands,&r,0)!=pdTRUE){scan_reserved=false;return ESP_ERR_TIMEOUT;}
 return ESP_OK;
}
