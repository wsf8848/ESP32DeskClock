#include "clock_timeparse.h"
#include <stdio.h>
#include <string.h>
bool clock_parse_http_date(const char *value, int64_t *epoch) {
  if (!value || !epoch)
    return false;
  char weekday[4] = {0}, month_name[4] = {0}, zone[4] = {0}, extra = 0;
  int day, year, hour, minute, second;
  if (sscanf(value, "%3s, %d %3s %d %d:%d:%d %3s %c", weekday, &day, month_name,
             &year, &hour, &minute, &second, zone, &extra) != 8)
    return false;
  const char *months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                          "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  int month = 0;
  for (int i = 0; i < 12; i++)
    if (!strcmp(month_name, months[i]))
      month = i + 1;
  if (!month || strcmp(zone, "GMT") || year < 2024 || year > 2035 || hour < 0 ||
      hour > 23 || minute < 0 || minute > 59 || second < 0 || second > 59)
    return false;
  const int days_in_month[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  int max = days_in_month[month - 1];
  if (month == 2 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0))
    max++;
  if (day < 1 || day > max)
    return false;
  int y = year - (month <= 2), era = y / 400, yoe = y - era * 400,
      doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1,
      doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  *epoch = ((int64_t)era * 146097 + doe - 719468) * 86400 + hour * 3600 +
           minute * 60 + second;
  return true;
}
