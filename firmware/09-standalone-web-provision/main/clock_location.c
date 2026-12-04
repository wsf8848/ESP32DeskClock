// 只解析设备公网IP服务响应；失败不修改输出，不把行政区或错误信息当城市。
#include "clock_location.h"
#include "cJSON.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
bool clock_location_parse(const char *json, clock_location_t *out) {
  if (!json || !out)
    return false;
  cJSON *root = cJSON_Parse(json);
  if (!root)
    return false;
  cJSON *success = cJSON_GetObjectItemCaseSensitive(root, "success");
  cJSON *city = cJSON_GetObjectItemCaseSensitive(root, "city");
  cJSON *lat = cJSON_GetObjectItemCaseSensitive(root, "latitude");
  cJSON *lon = cJSON_GetObjectItemCaseSensitive(root, "longitude");
  cJSON *zone = cJSON_GetObjectItemCaseSensitive(root, "timezone");
  cJSON *offset = cJSON_GetObjectItemCaseSensitive(zone, "offset");
  bool ok = cJSON_IsTrue(success) && cJSON_IsString(city) &&
            city->valuestring[0] && strlen(city->valuestring) < 64 &&
            cJSON_IsNumber(lat) && cJSON_IsNumber(lon) &&
            isfinite(lat->valuedouble) && isfinite(lon->valuedouble) &&
            fabs(lat->valuedouble) <= 90 && fabs(lon->valuedouble) <= 180 &&
            cJSON_IsNumber(offset) && isfinite(offset->valuedouble) &&
            offset->valuedouble >= -43200 && offset->valuedouble <= 50400 &&
            floor(offset->valuedouble) == offset->valuedouble;
  if (ok) {
    for (const unsigned char *s = (const unsigned char *)city->valuestring; *s;
         s++)
      if (*s < 32 || *s == 127)
        ok = false;
  }
  if (ok) {
    clock_location_t result = {0};
    snprintf(result.city, sizeof result.city, "%s", city->valuestring);
    result.lat = lat->valuedouble;
    result.lon = lon->valuedouble;
    result.utc_offset = offset->valueint;
    *out = result;
  }
  cJSON_Delete(root);
  return ok;
}
