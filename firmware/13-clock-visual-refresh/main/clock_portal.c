// 配网独立于UI/联网任务：DNS与HTTP永不执行阻塞NVS或TLS请求。
#include "clock_portal.h"
#include "clock_network.h"
#include "clock_model.h"
#include "cJSON.h"
#include "esp_http_server.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
static portMUX_TYPE lock=portMUX_INITIALIZER_UNLOCKED;
static clock_portal_view_t view;
static httpd_handle_t server;
static char token[33];
static esp_netif_t *ap_netif;
static _Atomic int64_t deadline;
static wifi_ap_record_t scans[24];
static uint16_t scan_count;
extern const char html_start[] asm("_binary_portal_html_start");
extern const char html_end[] asm("_binary_portal_html_end");
static void headers(httpd_req_t*r) {
 httpd_resp_set_hdr(r,"Connection","close");httpd_resp_set_hdr(r,"Cache-Control","no-store");httpd_resp_set_hdr(r,"X-Content-Type-Options","nosniff");
 httpd_resp_set_hdr(r,"Content-Security-Policy","default-src 'self'; script-src 'self' 'unsafe-inline'; style-src 'self' 'unsafe-inline'; frame-ancestors 'none'; base-uri 'none'; form-action 'self'");
}
static bool active(void) {bool b;portENTER_CRITICAL(&lock);b=view.active;portEXIT_CRITICAL(&lock);return b;}
static bool allowed(httpd_req_t*r) {
 if(!active()){httpd_resp_send_err(r,HTTPD_403_FORBIDDEN,"Open provisioning on clock first");return false;}
 return true;
}
static bool authorized(httpd_req_t*r) {
 if(!allowed(r)){return false;}
 char supplied[40];
 if(httpd_req_get_hdr_value_str(r,"X-Clock-Token",supplied,sizeof supplied)!=ESP_OK||strlen(supplied)!=32||strcmp(supplied,token)) {
  httpd_resp_send_err(r,HTTPD_403_FORBIDDEN,"Invalid session");return false;
 }
 return true;
}
static esp_err_t root(httpd_req_t*r) {
 if(!allowed(r)){return ESP_OK;}
 headers(r);httpd_resp_set_type(r,"text/html; charset=utf-8");
 return httpd_resp_send(r,html_start,html_end-html_start-1);
}
static esp_err_t status(httpd_req_t*r) {
 if(!allowed(r)){return ESP_OK;}
 clock_view_t v;clock_model_snapshot(&v);clock_network_diag_t d;clock_network_diag(&d);
 cJSON *j=cJSON_CreateObject();if(!j)return ESP_ERR_NO_MEM;
 cJSON_AddStringToObject(j,"token",token);cJSON_AddBoolToObject(j,"wifi",clock_network_online());
 wifi_ap_record_t ap={0};if(clock_network_online())esp_wifi_sta_get_ap_info(&ap);
 char ssid[33]={0};memcpy(ssid,ap.ssid,32);cJSON_AddStringToObject(j,"ssid",ssid);
 cJSON_AddBoolToObject(j,"pending",d.provision_pending);cJSON_AddBoolToObject(j,"saved",d.wifi_saved);
 cJSON_AddNumberToObject(j,"save_error",d.save_result);cJSON_AddBoolToObject(j,"time_valid",v.time_valid&&clock_model_get_mode()==0);
 cJSON_AddStringToObject(j,"time_source",clock_network_time_source());cJSON_AddStringToObject(j,"city",v.city);
 cJSON_AddStringToObject(j,"location_source",d.ip_location_valid?"IP自动":"备用城市");
 cJSON_AddBoolToObject(j,"weather_valid",v.weather_valid&&clock_model_get_mode()==0);cJSON_AddBoolToObject(j,"weather_stale",v.weather_stale);
 cJSON_AddNumberToObject(j,"temperature",v.temperature);cJSON_AddNumberToObject(j,"humidity",v.humidity);
 cJSON_AddNumberToObject(j,"weather_successes",d.weather_successes);
 clock_portal_view_t pv;clock_portal_snapshot(&pv);
 cJSON_AddBoolToObject(j,"scanning",pv.scanning);cJSON_AddNumberToObject(j,"scan_error",pv.scan_error);cJSON_AddNumberToObject(j,"scan_generation",pv.scan_generation);
 cJSON *list=cJSON_AddArrayToObject(j,"scan");wifi_ap_record_t copy[24];uint16_t count;
 portENTER_CRITICAL(&lock);count=scan_count;memcpy(copy,scans,count*sizeof *copy);portEXIT_CRITICAL(&lock);
 for(unsigned i=0;i<count;i++){cJSON*n=cJSON_CreateObject();memset(ssid,0,sizeof ssid);memcpy(ssid,copy[i].ssid,32);cJSON_AddStringToObject(n,"ssid",ssid);cJSON_AddNumberToObject(n,"rssi",copy[i].rssi);cJSON_AddBoolToObject(n,"open",copy[i].authmode==WIFI_AUTH_OPEN);cJSON_AddItemToArray(list,n);}
 char *body=cJSON_PrintUnformatted(j);cJSON_Delete(j);if(!body)return ESP_ERR_NO_MEM;headers(r);httpd_resp_set_type(r,"application/json");
 esp_err_t e=httpd_resp_sendstr(r,body);free(body);return e;
}
static esp_err_t save(httpd_req_t*r) {
 if(!authorized(r))return ESP_OK;
 if(r->content_len<2||r->content_len>512)return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"Invalid size");
 char type[64];if(httpd_req_get_hdr_value_str(r,"Content-Type",type,sizeof type)!=ESP_OK||strcmp(type,"application/json"))return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"JSON required");
 char body[513]={0};size_t used=0;while(used<r->content_len){int n=httpd_req_recv(r,body+used,r->content_len-used);if(n<=0){memset(body,0,sizeof body);return ESP_FAIL;}used+=n;}
 // cJSON字符串内部NUL会截断，拒绝该转义形式，不允许名字/密码被静默改变。
 if(strstr(body,"\\u0000")){memset(body,0,sizeof body);return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"Invalid NUL");}
 const char*end=NULL;cJSON*j=cJSON_ParseWithOpts(body,&end,true);memset(body,0,sizeof body);
 cJSON*s=cJSON_GetObjectItemCaseSensitive(j,"ssid"),*p=cJSON_GetObjectItemCaseSensitive(j,"password");
 esp_err_t e=ESP_ERR_INVALID_ARG;
 if(cJSON_IsString(s)&&cJSON_IsString(p))e=clock_network_config(s->valuestring,p->valuestring);
 if(cJSON_IsString(p)){memset(p->valuestring,0,strlen(p->valuestring));}
 cJSON_Delete(j);
 if(e!=ESP_OK)return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"Invalid credentials, pending request or queue full");
 deadline=esp_timer_get_time()+600000000LL;headers(r);httpd_resp_set_status(r,"202 Accepted");httpd_resp_set_type(r,"application/json");
 return httpd_resp_sendstr(r,"{\"accepted\":true,\"saved\":false}");
}
static esp_err_t scan(httpd_req_t*r) {
 if(!authorized(r)){return ESP_OK;}
 esp_err_t e=clock_network_scan();
 if(e!=ESP_OK){httpd_resp_set_status(r,"409 Conflict");}
 headers(r);httpd_resp_set_type(r,"application/json");
 return httpd_resp_sendstr(r,e==ESP_OK?"{\"accepted\":true}":"{\"accepted\":false,\"retry\":true}");
}
static esp_err_t missing(httpd_req_t*r,httpd_err_code_t e) {
 (void)e;if(!active())return httpd_resp_send_err(r,HTTPD_403_FORBIDDEN,"Open provisioning on clock first");
 httpd_resp_set_status(r,"302 Found");httpd_resp_set_hdr(r,"Location","http://192.168.4.1/");httpd_resp_set_hdr(r,"Connection","close");httpd_resp_sendstr(r,"");return ESP_FAIL;
}
static void dns_task(void*arg) {
 (void)arg;uint8_t q[512],out[528];
 while(1){if(!active()){vTaskDelay(pdMS_TO_TICKS(300));continue;}
  int fd=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);if(fd<0){vTaskDelay(pdMS_TO_TICKS(500));continue;}
  struct sockaddr_in a={.sin_family=AF_INET,.sin_port=htons(53)};inet_pton(AF_INET,"192.168.4.1",&a.sin_addr);
  struct timeval t={.tv_sec=1};setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&t,sizeof t);
  if(bind(fd,(struct sockaddr*)&a,sizeof a)<0){close(fd);vTaskDelay(pdMS_TO_TICKS(500));continue;}
  while(active()) {
   struct sockaddr_in from;socklen_t l=sizeof from;int n=recvfrom(fd,q,sizeof q,0,(struct sockaddr*)&from,&l);
   if(n<17||q[4]!=0||q[5]!=1||(q[2]&0x80))continue;
   int k=12;while(k<n&&q[k]){unsigned len=q[k];if(len>63||k+len+1>=n){k=n;break;}k+=len+1;}
   if(k+5>n){continue;}
   k++;unsigned type=(q[k]<<8)|q[k+1],cls=(q[k+2]<<8)|q[k+3];k+=4;
   memcpy(out,q,k);out[2]=0x81;out[3]=0x80;out[6]=out[7]=out[8]=out[9]=out[10]=out[11]=0;
   if(type==1&&cls==1){out[7]=1;const uint8_t answer[]={0xc0,0x0c,0,1,0,1,0,0,0,0,0,4,192,168,4,1};memcpy(out+k,answer,sizeof answer);k+=sizeof answer;}
   sendto(fd,out,k,0,(struct sockaddr*)&from,l);
  }close(fd);
 }
}
void clock_portal_init(void) {
 esp_log_level_set("httpd_uri",ESP_LOG_ERROR);
 ap_netif=esp_netif_create_default_wifi_ap();assert(ap_netif);uint8_t mac[6];ESP_ERROR_CHECK(esp_read_mac(mac,ESP_MAC_WIFI_SOFTAP));
 snprintf(view.ssid,sizeof view.ssid,"DeskClock-%02X%02X",mac[4],mac[5]);uint8_t random[16];esp_fill_random(random,sizeof random);
 strcpy(view.key,"12345678");
 for(unsigned i=0;i<16;i++){snprintf(token+i*2,3,"%02x",random[i]);}
 memset(random,0,sizeof random);
 ESP_ERROR_CHECK(xTaskCreate(dns_task,"portal_dns",4096,NULL,2,NULL)==pdPASS?ESP_OK:ESP_ERR_NO_MEM);
}
esp_err_t clock_portal_apply(bool enabled) {
 esp_err_t e=ESP_OK;
 if(enabled) {
  e=esp_wifi_set_mode(WIFI_MODE_APSTA);
  wifi_config_t c={0};memcpy(c.ap.ssid,view.ssid,strlen(view.ssid));c.ap.ssid_len=strlen(view.ssid);
  memcpy(c.ap.password,view.key,strlen(view.key));c.ap.authmode=WIFI_AUTH_WPA2_PSK;c.ap.max_connection=4;c.ap.channel=1;c.ap.pmf_cfg.required=false;
  if(e==ESP_OK){e=esp_wifi_set_config(WIFI_IF_AP,&c);}
  memset(&c,0,sizeof c);
  if(e==ESP_OK&&!server) {
   httpd_config_t h=HTTPD_DEFAULT_CONFIG();h.stack_size=8192;h.lru_purge_enable=true;h.max_uri_handlers=8;h.max_open_sockets=8;h.recv_wait_timeout=3;h.send_wait_timeout=3;
   e=httpd_start(&server,&h);
   if(e==ESP_OK){httpd_uri_t u={.uri="/",.method=HTTP_GET,.handler=root};httpd_register_uri_handler(server,&u);
    u=(httpd_uri_t){.uri="/api/status",.method=HTTP_GET,.handler=status};httpd_register_uri_handler(server,&u);
    u=(httpd_uri_t){.uri="/save",.method=HTTP_POST,.handler=save};httpd_register_uri_handler(server,&u);
    u=(httpd_uri_t){.uri="/api/scan",.method=HTTP_POST,.handler=scan};httpd_register_uri_handler(server,&u);
    httpd_register_err_handler(server,HTTPD_404_NOT_FOUND,missing);
   }
  }
  deadline=esp_timer_get_time()+600000000LL;
 }else e=esp_wifi_set_mode(WIFI_MODE_STA);
 portENTER_CRITICAL(&lock);view.active=enabled&&e==ESP_OK;view.error=e;view.generation++;portEXIT_CRITICAL(&lock);
 ESP_LOGI("PORTAL","Provisioning %s result=%s",enabled?"opened":"closed",esp_err_to_name(e));
 if(enabled&&e==ESP_OK)clock_network_scan();
 return e;
}
void clock_portal_snapshot(clock_portal_view_t*out) {portENTER_CRITICAL(&lock);*out=view;portEXIT_CRITICAL(&lock);}
void clock_portal_scan_done(void) {
 wifi_ap_record_t list[24];uint16_t n=24;esp_err_t e=esp_wifi_scan_get_ap_records(&n,list);if(e!=ESP_OK){clock_portal_scan_state(false,e);return;}
 portENTER_CRITICAL(&lock);scan_count=n;memcpy(scans,list,n*sizeof *list);view.scanning=false;view.scan_error=ESP_OK;view.scan_generation++;view.generation++;portEXIT_CRITICAL(&lock);
 ESP_LOGI("PORTAL","Scan completed count=%u",(unsigned)n);
}
void clock_portal_station_changed(void) {
 esp_netif_ip_info_t i;char ip[16]="";esp_netif_t*n=esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
 if(n&&esp_netif_get_ip_info(n,&i)==ESP_OK)snprintf(ip,sizeof ip,IPSTR,IP2STR(&i.ip));
 portENTER_CRITICAL(&lock);memcpy(view.station_ip,ip,sizeof ip);view.generation++;portEXIT_CRITICAL(&lock);
}
void clock_portal_maintain(bool pending) {if(active()&&!pending&&esp_timer_get_time()>deadline)clock_portal_apply(false);}

void clock_portal_scan_state(bool scanning, esp_err_t error) {
 portENTER_CRITICAL(&lock);view.scanning=scanning;view.scan_error=error;view.generation++;portEXIT_CRITICAL(&lock);
}
