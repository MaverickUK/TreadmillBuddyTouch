// History: week bars, month calendar heatmap and year by month.
#include <stdio.h>
#include <string.h>

#include "app/dates.h"
#include "app/history.h"
#include "app/screens.h"
#include "app/store.h"

using namespace gfx;
using ui::Rect;

StatsState g_stats;

static void total_cell(int x, const char *caps, const char *value, const char *unit) {
  ui::label_caps(x, 94, caps);
  int w = text(x, 126, F_G26, C::TEXT, value);
  if (unit) text(x + w + 5, 126, F_I14M, C::MUTED, unit);
}

static void day_detail_text(char *out, size_t n, int32_t day) {
  DayTotal d = history_day(day);
  if (!d.sessions) {
    snprintf(out, n, "No walks");
    return;
  }
  snprintf(out, n, "%s km · %s · %d walk%s", fmt_km(d.dist_m), fmt_duration(d.secs), d.sessions, d.sessions == 1 ? "" : "s");
}

static void draw_week(int32_t t) {
  RangeTotal r = history_range(t - 6, t);
  total_cell(20, "DISTANCE", fmt_km(r.dist_m), "km");
  total_cell(169, "TIME", fmt_duration(r.secs), nullptr);
  char g[8];
  snprintf(g, sizeof g, "%d", r.goal_days);
  total_cell(318, "GOAL MET", g, "of 7 days");

  rrect(20, 146, 440, 246, 18, C::SURFACE);
  DateTime a = split_time((int64_t)(t - 6) * 86400), b = split_time((int64_t)t * 86400);
  if (a.month == b.month) textf(34, 172, F_I13M, C::MUTED, LEFT, "Last 7 days · %d–%d %s", a.day, b.day, month_short(b.month));
  else textf(34, 172, F_I13M, C::MUTED, LEFT, "Last 7 days · %d %s – %d %s", a.day, month_short(a.month), b.day, month_short(b.month));
  char goal_lbl[24];
  snprintf(goal_lbl, sizeof goal_lbl, "%s km goal", fmt_km(g_settings.goal_m));
  int gw = text(446, 172, F_I13M, C::MUTED, goal_lbl, RIGHT);
  for (int k = 0; k < 3; k++) rect(446 - gw - 26 + k * 6, 167, 4, 2, C::GOAL_TEXT);

  float scale = g_settings.goal_m * 1.33f;
  for (int i = 0; i < 7; i++) {
    float m = history_day(t - 6 + i).dist_m * 1.1f;
    if (m > scale) scale = m;
  }
  const int bottom = 360, plot = 150;
  int gy = bottom - (int)(g_settings.goal_m / scale * plot);
  for (int x = 34; x < 446; x += 10) rect(x, gy, 6, 2, C::GOAL_TEXT, 170);

  const float cw = (412 - 6 * 10) / 7.0f;
  for (int i = 0; i < 7; i++) {
    int32_t d = t - 6 + i;
    DayTotal dt = history_day(d);
    int x = (int)(34 + i * (cw + 10));
    int h = dt.dist_m ? (int)(dt.dist_m / scale * plot) : 4;
    if (h < 4) h = 4;
    bool sel = d == g_stats.sel_day;
    Color c = dt.dist_m == 0 ? C::SURFACE2 : (dt.dist_m >= g_settings.goal_m ? C::GO : C::ACCENT);
    rrect(x, bottom - h, (int)cw, h, 6, c);
    if (sel) rrect_stroke(x - 3, bottom - h - 3, (int)cw + 6, h + 6, 9, 2, C::WHITE);
    Color lc = sel ? C::WHITE : C::MUTED;
    text(x + (int)cw / 2, bottom - h - 8, F_G13, lc, dt.dist_m ? fmt_km(dt.dist_m) : "–", CENTER);
    DateTime dd = split_time((int64_t)d * 86400);
    if (i == 6) text(x + (int)cw / 2, 380, F_I12S, lc, "Today", CENTER);
    else textf(x + (int)cw / 2, 380, F_I12S, lc, CENTER, "%s", weekday_short(dd.weekday));
    Rect hit{x - 5, 180, (int)cw + 10, 210};
    if (ui::clicked(hit)) g_stats.sel_day = d;
  }

  int32_t sd = g_stats.sel_day >= t - 6 && g_stats.sel_day <= t ? g_stats.sel_day : t;
  rrect(20, 404, 440, 56, 16, C::SURFACE);
  DateTime sdt = split_time((int64_t)sd * 86400);
  int w;
  if (sd == t) w = text(36, 438, F_I16B, C::TEXT, "Today");
  else w = textf(36, 438, F_I16B, C::TEXT, LEFT, "%s %d %s", weekday_short(sdt.weekday), sdt.day, month_short(sdt.month));
  char det[64];
  day_detail_text(det, sizeof det, sd);
  text(36 + w + 12, 438, F_I14M, C::TEXT2, det);
}

static bool nav_row(const char *title, const char *sub, bool can_next) {
  bool changed = false;
  if (ui::icon_button(Rect{20, 76, 48, 48}, 14, C::SURFACE, ui::icon::back, C::TEXT)) {
    if (g_stats.view == 1) g_stats.month_back++; else g_stats.year_back++;
    changed = true;
  }
  if (ui::icon_button(Rect{412, 76, 48, 48}, 14, C::SURFACE, ui::icon::forward, can_next ? C::TEXT : C::DIM) && can_next) {
    if (g_stats.view == 1) g_stats.month_back--; else g_stats.year_back--;
    changed = true;
  }
  text(240, 97, F_I18B, C::TEXT, title, CENTER);
  text(240, 118, F_I13M, C::TEXT2, sub, CENTER);
  return changed;
}

static void draw_month(int32_t t) {
  DateTime now = split_time((int64_t)t * 86400);
  int y = now.year, m = now.month - g_stats.month_back;
  while (m < 1) { m += 12; y--; }
  int32_t first = days_from_civil(y, m, 1);
  int dim = days_in_month(y, m);
  RangeTotal r = history_range(first, first + dim - 1);

  char title[24], sub[64];
  snprintf(title, sizeof title, "%s %d", month_long(m), y);
  snprintf(sub, sizeof sub, "%s km · %s · goal met %d×", fmt_km(r.dist_m), fmt_duration(r.secs), r.goal_days);
  if (nav_row(title, sub, g_stats.month_back > 0)) g_stats.sel_day = -1;

  static const char *const WD[7] = {"MON", "TUE", "WED", "THU", "FRI", "SAT", "SUN"};
  const float cw = (440 - 6 * 6) / 7.0f;
  for (int i = 0; i < 7; i++) ui::label_caps((int)(20 + i * (cw + 6) + cw / 2), 148, WD[i], C::MUTED, CENTER);

  int offset = weekday_of(first);
  int rows = (offset + dim + 6) / 7;
  const int top = 158, avail = 432 - top;
  int ch = (avail - (rows - 1) * 6) / rows;
  for (int d = 1; d <= dim; d++) {
    int cell = offset + d - 1;
    int x = (int)(20 + (cell % 7) * (cw + 6)), yy = top + (cell / 7) * (ch + 6);
    int32_t day = first + d - 1;
    char num[4];
    snprintf(num, sizeof num, "%d", d);
    if (day > t) {
      rrect_stroke(x, yy, (int)cw, ch, 10, 1, C::SURFACE2);
      text(x + 7, yy + 17, F_I13S, C::DIM, num);
      continue;
    }
    DayTotal dt = history_day(day);
    float km = dt.dist_m / 1000.0f;
    float goal_km = g_settings.goal_m / 1000.0f;
    Color bg = dt.dist_m == 0 ? C::HEAT0 : (km < goal_km * 0.66f ? C::HEAT1 : (km < goal_km ? C::HEAT2 : C::ACCENT));
    Color fg = km >= goal_km && dt.dist_m ? C::ACCENT_INK : C::TEXT;
    rrect(x, yy, (int)cw, ch, 10, bg);
    if (day == g_stats.sel_day) rrect_stroke(x, yy, (int)cw, ch, 10, 2, C::WHITE);
    else if (day == t) rrect_stroke(x, yy, (int)cw, ch, 10, 2, C::TEXT2);
    text(x + 7, yy + 17, F_I13S, fg, num);
    if (dt.dist_m) {
      char k[8];
      snprintf(k, sizeof k, "%.1f", km);
      text(x + (int)cw - 7, yy + ch - 7, F_G13, fg, k, RIGHT);
    }
    Rect hit{x, yy, (int)cw, ch};
    if (ui::clicked(hit)) g_stats.sel_day = day;
  }

  if (g_stats.sel_day >= first && g_stats.sel_day < first + dim) {
    DateTime sd = split_time((int64_t)g_stats.sel_day * 86400);
    char det[64];
    day_detail_text(det, sizeof det, g_stats.sel_day);
    textf(20, 458, F_I13M, C::TEXT2, LEFT, "%s %d %s · %s", weekday_short(sd.weekday), sd.day, month_short(sd.month), det);
  } else {
    text(20, 458, F_I12M, C::MUTED, "0 km");
    Color sw[4] = {C::HEAT0, C::HEAT1, C::HEAT2, C::ACCENT};
    for (int i = 0; i < 4; i++) rrect(58 + i * 24, 448, 18, 12, 3, sw[i]);
    text(156, 458, F_I12M, C::MUTED, "goal+");
    text(460, 458, F_I12M, C::MUTED, "Tap a day for details", RIGHT);
  }
}

static void draw_year(int32_t t) {
  DateTime now = split_time((int64_t)t * 86400);
  int y = now.year - g_stats.year_back;
  int32_t first = days_from_civil(y, 1, 1), last = days_from_civil(y, 12, 31);
  RangeTotal r = history_range(first, last);
  char title[8], sub[64];
  snprintf(title, sizeof title, "%d", y);
  snprintf(sub, sizeof sub, "%s km · %s · %d active days", fmt_km(r.dist_m), fmt_duration(r.secs), r.active_days);
  nav_row(title, sub, g_stats.year_back > 0);

  float months[12];
  float mx = 1000;
  for (int m = 1; m <= 12; m++) {
    int32_t a = days_from_civil(y, m, 1);
    RangeTotal mt = history_range(a, a + days_in_month(y, m) - 1);
    months[m - 1] = mt.dist_m;
    if (mt.dist_m * 1.15f > mx) mx = mt.dist_m * 1.15f;
  }
  rrect(20, 140, 440, 280, 18, C::SURFACE);
  const int bottom = 386, plot = 200;
  const float cw = (412 - 11 * 6) / 12.0f;
  for (int m = 0; m < 12; m++) {
    int x = (int)(34 + m * (cw + 6));
    bool current = g_stats.year_back == 0 && m + 1 == now.month;
    bool future = g_stats.year_back == 0 && m + 1 > now.month;
    int h = months[m] > 0 ? (int)(months[m] / mx * plot) : 4;
    if (h < 4) h = 4;
    rrect(x, bottom - h, (int)cw, h, 5, future ? C::SURFACE2 : (current ? C::ACCENT : C::HEAT2));
    if (months[m] > 0) {
      char k[8];
      snprintf(k, sizeof k, "%d", (int)(months[m] / 1000 + 0.5f));
      text(x + (int)cw / 2, bottom - h - 6, F_I11S, current ? C::WHITE : C::MUTED, k, CENTER);
    }
    text(x + (int)cw / 2, 406, F_I12S, current ? C::WHITE : C::MUTED, month_short(m + 1), CENTER);
  }
  text(20, 452, F_I13M, C::MUTED, "Monthly distance in km");
  textf(460, 452, F_I13M, C::TEXT2, RIGHT, "%d walks this year", r.sessions);
}

void draw_stats(uint32_t) {
  header("History", Screen::Home);
  static const char *const tabs[3] = {"Week", "Month", "Year"};
  int t = ui::segmented(Rect{236, 18, 224, 48}, tabs, 3, g_stats.view);
  if (t >= 0) { g_stats.view = t; g_stats.month_back = 0; g_stats.year_back = 0; g_stats.sel_day = -1; }
  int32_t d = today();
  if (g_stats.view == 0) draw_week(d);
  else if (g_stats.view == 1) draw_month(d);
  else draw_year(d);
}
