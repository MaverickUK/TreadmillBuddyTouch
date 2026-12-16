#include "app/history.h"

#include <string.h>

namespace {

constexpr int DAYS = 400;   // enough for a year view plus slack
DayTotal days[DAYS];
int32_t base_day = 0;      // day number of days[0]
bool have_base = false;

constexpr int RECENT = 16;
SessionRecord recent[RECENT];
int recent_count = 0;

void slide_to(int32_t day) {
  // keep `day` inside the window, moving the window forward if needed
  if (!have_base) {
    base_day = day - (DAYS - 1);
    have_base = true;
    return;
  }
  int32_t shift = day - (base_day + DAYS - 1);
  if (shift <= 0) return;
  if (shift >= DAYS) {
    memset(days, 0, sizeof days);
  } else {
    memmove(days, days + shift, (DAYS - shift) * sizeof(DayTotal));
    memset(days + (DAYS - shift), 0, shift * sizeof(DayTotal));
  }
  base_day += shift;
}

void add(const SessionRecord &r) {
  int32_t day = (int32_t)(r.start / 86400);
  slide_to(day);
  int idx = day - base_day;
  if (idx >= 0 && idx < DAYS) {
    days[idx].dist_m += r.dist_m;
    days[idx].secs += r.dur_s;
    days[idx].sessions++;
    days[idx].kcal += r.kcal;
  }
  if (recent_count < RECENT) {
    recent[recent_count++] = r;
  } else {
    memmove(recent, recent + 1, (RECENT - 1) * sizeof(SessionRecord));
    recent[RECENT - 1] = r;
  }
}

void visit(const SessionRecord &r, void *) { add(r); }

}  // namespace

void history_load() {
  memset(days, 0, sizeof days);
  have_base = false;
  recent_count = 0;
  log_scan(visit, nullptr);
}

void history_add(const SessionRecord &r) { add(r); }

DayTotal history_day(int32_t day) {
  DayTotal z{};
  if (!have_base) return z;
  int idx = day - base_day;
  if (idx < 0 || idx >= DAYS) return z;
  return days[idx];
}

int history_streak(int32_t today) {
  int32_t d = today;
  if (history_day(d).sessions == 0) d--;  // today not walked yet: count up to yesterday
  int n = 0;
  while (history_day(d).sessions > 0 && n < DAYS) { n++; d--; }
  return n;
}

RangeTotal history_range(int32_t first, int32_t last) {
  RangeTotal t{};
  for (int32_t d = first; d <= last; d++) {
    DayTotal x = history_day(d);
    t.dist_m += x.dist_m;
    t.secs += x.secs;
    t.sessions += x.sessions;
    if (x.sessions) t.active_days++;
    if (x.dist_m >= g_settings.goal_m && x.dist_m > 0) t.goal_days++;
  }
  return t;
}

int history_sessions_on(int32_t day, SessionRecord *out, int max) {
  int n = 0;
  for (int i = recent_count - 1; i >= 0 && n < max; i--) {
    if ((int32_t)(recent[i].start / 86400) == day) out[n++] = recent[i];
  }
  return n;
}
