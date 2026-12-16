#include "app/clock.h"

#include "app/dates.h"
#include "app/store.h"
#include "hal.h"

namespace {

enum Rule : uint8_t { NONE, EU, US, AU, NZ };

// Index 0 is the default. Keep the order stable: the index is saved in Settings.
const TimeZone ZONES[] = {
    {"UK", "GMT / BST", 0, EU},
    {"Ireland", "GMT / IST", 0, EU},
    {"Portugal", "WET / WEST", 0, EU},
    {"Central Europe", "CET / CEST", 60, EU},
    {"Eastern Europe", "EET / EEST", 120, EU},
    {"UTC", "no summer time", 0, NONE},
    {"US Eastern", "EST / EDT", -300, US},
    {"US Central", "CST / CDT", -360, US},
    {"US Mountain", "MST / MDT", -420, US},
    {"Arizona", "MST", -420, NONE},
    {"US Pacific", "PST / PDT", -480, US},
    {"India", "IST", 330, NONE},
    {"Japan", "JST", 540, NONE},
    {"Australia East", "AEST / AEDT", 600, AU},
    {"New Zealand", "NZST / NZDT", 720, NZ},
};
constexpr int ZONE_COUNT = sizeof ZONES / sizeof ZONES[0];

// Day number of the n-th (1-based; 0 = last) Sunday of a month.
int32_t nth_sunday(int y, int m, int n) {
  if (n == 0) {
    int32_t last = days_from_civil(y, m, days_in_month(y, m));
    return last - (weekday_of(last) + 1) % 7;  // weekday 6 = Sunday
  }
  int32_t first = days_from_civil(y, m, 1);
  int32_t sun = first + (6 - weekday_of(first) + 7) % 7;
  return sun + (n - 1) * 7;
}

}  // namespace

int tz_count() { return ZONE_COUNT; }
const TimeZone &tz_get(int i) { return ZONES[(i >= 0 && i < ZONE_COUNT) ? i : 0]; }

bool tz_is_summer(int zone, int64_t utc) {
  const TimeZone &z = tz_get(zone);
  DateTime t = split_time(utc);
  int y = t.year;
  int64_t std = z.std_min * 60;
  switch (z.rule) {
    case EU: {  // last Sunday of March 01:00 UTC to last Sunday of October 01:00 UTC
      int64_t on = (int64_t)nth_sunday(y, 3, 0) * 86400 + 3600;
      int64_t off = (int64_t)nth_sunday(y, 10, 0) * 86400 + 3600;
      return utc >= on && utc < off;
    }
    case US: {  // 2nd Sunday of March 02:00 local standard to 1st Sunday of November 02:00 local summer
      int64_t on = (int64_t)nth_sunday(y, 3, 2) * 86400 + 7200 - std;
      int64_t off = (int64_t)nth_sunday(y, 11, 1) * 86400 + 7200 - (std + 3600);
      return utc >= on && utc < off;
    }
    case AU: {  // southern hemisphere: summer from 1st Sunday of October to 1st Sunday of April (02:00/03:00 local)
      int64_t off = (int64_t)nth_sunday(y, 4, 1) * 86400 + 10800 - (std + 3600);
      int64_t on = (int64_t)nth_sunday(y, 10, 1) * 86400 + 7200 - std;
      return utc < off || utc >= on;
    }
    case NZ: {  // last Sunday of September to 1st Sunday of April
      int64_t off = (int64_t)nth_sunday(y, 4, 1) * 86400 + 10800 - (std + 3600);
      int64_t on = (int64_t)nth_sunday(y, 9, 0) * 86400 + 7200 - std;
      return utc < off || utc >= on;
    }
    default:
      return false;
  }
}

int tz_offset_s(int zone, int64_t utc) {
  return tz_get(zone).std_min * 60 + (tz_is_summer(zone, utc) ? 3600 : 0);
}

int64_t local_from_utc(int64_t utc) { return utc + tz_offset_s(g_settings.tz, utc); }

int64_t local_now() {
  if (!hal::clock_valid()) return 0;
  return local_from_utc(hal::clock_utc());
}

void local_set(int64_t local) {
  // Guess with the standard offset, then correct with the offset in force at
  // that moment (only ambiguous in the hour the clocks go back).
  int64_t utc = local - tz_get(g_settings.tz).std_min * 60;
  utc = local - tz_offset_s(g_settings.tz, utc);
  hal::clock_set_utc(utc);
}
