// Local time on top of the UTC hardware clock: time zones with their summer-time
// rules, and the app's view of "now". Walk records and the history keep local
// time, so a day in the stats is the day as you lived it.
#pragma once
#include <stdint.h>

struct TimeZone {
  const char *name;      // "UK"
  const char *detail;    // "GMT / BST"
  int16_t std_min;       // standard offset from UTC, minutes
  uint8_t rule;          // summer-time rule, see clock.cpp
};

int tz_count();
const TimeZone &tz_get(int i);
int tz_offset_s(int zone, int64_t utc);   // seconds to add to UTC
bool tz_is_summer(int zone, int64_t utc);

int64_t local_now();                      // local epoch seconds (0 if the clock isn't set)
void local_set(int64_t local);            // set the clock from a local time
int64_t local_from_utc(int64_t utc);
