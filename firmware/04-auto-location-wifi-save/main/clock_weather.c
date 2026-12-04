#include "clock_weather.h"
#include "cJSON.h"
#include <math.h>
static bool number(const cJSON *o, const char *key, double *v) {
    const cJSON *j = cJSON_GetObjectItemCaseSensitive(o, key);
    if (!cJSON_IsNumber(j) || !isfinite(j->valuedouble))
        return false;
    *v = j->valuedouble;
    return true;
}
static bool first(const cJSON *o, const char *key, double *v) {
    const cJSON *a = cJSON_GetObjectItemCaseSensitive(o, key);
    const cJSON *j = cJSON_GetArrayItem(a, 0);
    if (!cJSON_IsArray(a) || !cJSON_IsNumber(j) || !isfinite(j->valuedouble))
        return false;
    *v = j->valuedouble;
    return true;
}
bool clock_weather_parse(const char *s, clock_weather_t *out) {
    cJSON *root = cJSON_Parse(s);
    if (!root)
        return false;
    const cJSON *cur = cJSON_GetObjectItemCaseSensitive(root, "current"),
                *daily = cJSON_GetObjectItemCaseSensitive(root, "daily");
    double t, h, lo, hi, c;
    bool ok = number(cur, "temperature_2m", &t) && number(cur, "relative_humidity_2m", &h) &&
              number(cur, "weather_code", &c) && first(daily, "temperature_2m_min", &lo) &&
              first(daily, "temperature_2m_max", &hi);
    if (ok)
        ok = t >= -90 && t <= 65 && h >= 0 && h <= 100 && lo >= -90 && hi <= 65 && lo <= hi && c >= 0 &&
             c <= 99;
    if (ok)
        *out = (clock_weather_t){(int)lround(t), (int)lround(h), (int)lround(lo), (int)lround(hi), (int)c};
    cJSON_Delete(root);
    return ok;
}
