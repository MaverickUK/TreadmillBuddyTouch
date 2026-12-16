// Daily roll-ups of the session log, kept in RAM for instant charts.
#pragma once
#include <stdint.h>
#include "app/store.h"

struct DayTotal {
  uint32_t dist_m;
  uint32_t secs;
  uint16_t sessions;
  uint16_t kcal;
};

void history_load();                       // scan the flash log
void history_add(const SessionRecord &r);  // after logging a new session
DayTotal history_day(int32_t day);         // day = days since 1970
int history_streak(int32_t today);         // consecutive active days ending today (or yesterday)

struct RangeTotal {
  uint32_t dist_m, secs;
  int active_days, goal_days, sessions;
};
RangeTotal history_range(int32_t first_day, int32_t last_day);

// Latest sessions of a day (newest first), for the day detail line
int history_sessions_on(int32_t day, SessionRecord *out, int max);
