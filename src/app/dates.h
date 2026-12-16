// Calendar helpers (proleptic Gregorian, local time, no time zones).
#pragma once
#include <stdint.h>

struct DateTime {
  int year, month, day;      // month 1..12
  int hour, minute, second;
  int weekday;               // 0 = Monday
  int32_t days;              // days since 1970-01-01
};

int32_t days_from_civil(int y, int m, int d);
void civil_from_days(int32_t z, int &y, int &m, int &d);
inline int weekday_of(int32_t days) { return (int)((days % 7 + 7 + 3) % 7); }  // 1970-01-01 was a Thursday
DateTime split_time(int64_t epoch);
int days_in_month(int y, int m);

const char *weekday_short(int wd);    // "Mon"
const char *weekday_letter(int wd);   // "M"
const char *month_short(int m);       // "Dec"
const char *month_long(int m);        // "December"
