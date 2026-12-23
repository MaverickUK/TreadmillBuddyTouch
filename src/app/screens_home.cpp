// Home, clock setting and programme picker screens.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "app/clock.h"
#include "app/dates.h"
#include "app/history.h"
#include "app/netsync.h"
#include "app/screens.h"
#include "app/session.h"
#include "app/store.h"
#include "hal.h"

using namespace gfx;
using ui::Rect;

int64_t g_clock_edit = 0;
bool g_clock_manual = false;

// --- Clock ------------------------------------------------------------------------
// Shown at power-up when the clock isn't running. With a Wi-Fi network saved it
// waits for the internet time (and moves on to Home by itself); otherwise, or
// if the user prefers, the date and time are set by hand.

static void draw_clock_waiting(uint32_t now) {
  hal::NetStatus st = hal::net_status();
  text(20, 58, F_I26B, C::TEXT, "Setting the clock");
  text(20, 86, F_I14M, C::MUTED, "Walks are logged by day, so the Presto needs the");
  text(20, 106, F_I14M, C::MUTED, "date. It gets it over Wi-Fi each time it starts.");
  spinner(240, 214, 42, now);
  if (st.state == hal::NetState::Querying) text(240, 306, F_I18B, C::TEXT, "Getting the time…", CENTER);
  else textf(240, 306, F_I18B, C::TEXT, CENTER, "Connecting to %s…", g_settings.wifi_ssid);
  text(240, 332, F_I14M, C::MUTED, "This usually takes a few seconds", CENTER);
  if (ui::outline_button(Rect{20, 388, 440, 72}, 18, C::LINE, C::TEXT, F_I18B, "Set it by hand")) g_clock_manual = true;
}

void draw_clock_set(uint32_t now) {
  bool configured = netsync_configured();
  if (configured && !g_clock_manual && (netsync_busy() || netsync_attempts() == 0)) {
    draw_clock_waiting(now);
    return;
  }
  hal::NetStatus st = hal::net_status();
  text(20, 58, F_I26B, C::TEXT, "Set date & time");
  if (configured && st.state == hal::NetState::Failed) {
    textf(20, 88, F_I14S, C::DANGER, LEFT, "Wi-Fi: %s", net_error_text(st.error));
    text(20, 108, F_I14M, C::MUTED, "Set it by hand, or tap Wi-Fi to change network.");
  } else if (configured && netsync_busy()) {
    text(20, 88, F_I14M, C::MUTED, netsync_status_line());
    text(20, 108, F_I14M, C::MUTED, "If it gets through, this screen closes itself.");
  } else {
    text(20, 88, F_I14M, C::MUTED, "Walks are logged by day. Add Wi-Fi and the");
    text(20, 108, F_I14M, C::MUTED, "clock sets itself whenever the Presto starts.");
  }
  if (ui::outline_button(Rect{360, 24, 100, 44}, 14, C::LINE, C::TEXT, F_I14S, "Wi-Fi")) wifi_open(Screen::ClockSet);

  DateTime t = split_time(g_clock_edit);
  textf(240, 168, F_G34, C::TEXT, CENTER, "%s %d %s %d", weekday_short(t.weekday), t.day, month_short(t.month), t.year);
  // The big digits font has numbers only, so am/pm goes alongside in Inter.
  char hm[8];
  snprintf(hm, sizeof hm, "%d:%02d", hour12(t.hour), t.minute);
  int hw = text_width(F_G64, hm), aw = text_width(F_I22B, ampm(t.hour));
  int hx = 240 - (hw + 8 + aw) / 2;
  text(hx, 248, F_G64, C::ACCENT, hm);
  text(hx + hw + 8, 248, F_I22B, C::ACCENT, ampm(t.hour));

  static const char *const labels[3] = {"DAY", "HOUR", "MINUTE"};
  static const int64_t steps[3] = {86400, 3600, 60};
  for (int i = 0; i < 3; i++) {
    int x = 20 + i * 150;
    ui::label_caps(x + 70, 288, labels[i], C::MUTED, CENTER);
    if (ui::step_button(Rect{x + 4, 298, 62, 60}, false, C::SURFACE, 16)) g_clock_edit -= steps[i];
    if (ui::step_button(Rect{x + 74, 298, 62, 60}, true, C::SURFACE, 16)) g_clock_edit += steps[i];
  }
  if (ui::fill_button(Rect{20, 388, 440, 72}, 18, C::GO, C::GO_INK, F_I20B, "Looks right", ui::icon::check)) {
    int64_t e = g_clock_edit - g_clock_edit % 60;
    local_set(e);
    g_settings.last_epoch = (uint32_t)e;
    settings_touch();
    app_go(Screen::Home);
  }
}

// --- Home -------------------------------------------------------------------------

static void start_last() {
  Programme p;
  if (g_settings.has_last) p = g_settings.last;
  else make_programme(p, PAT_HILLS);
  session_begin(p);
  app_go(Screen::Walk);
}

void draw_home(uint32_t) {
  int64_t now_e = local_now();
  DateTime t = split_time(now_e);
  textf(20, 36, F_I15M, C::MUTED, LEFT, "%s %d %s", weekday_short(t.weekday), t.day, month_short(t.month));
  text(460, 36, F_I15S, C::TEXT, fmt_hm(t.hour, t.minute), RIGHT);

  // Today card
  rrect(20, 54, 440, 208, 20, C::SURFACE);
  int32_t d0 = t.days;
  DayTotal td = history_day(d0);
  float goal = g_settings.goal_m ? g_settings.goal_m : 1;
  float pct = td.dist_m / goal;
  const float cx = 96, cy = 130;
  // Goal ring: blue up to the goal, a full green ring at 100%, then each extra
  // goal's worth laps over the top in a new colour (gold, then orange).
  static const Color LAPS[] = {C::GO, C::WARN, C::STREAK};
  arc(cx, cy, 52, 12, 0, 360, C::SURFACE2);
  if (pct < 1) {
    if (pct > 0) arc(cx, cy, 52, 12, 0, 360 * pct, C::ACCENT);
  } else {
    int lap = (int)pct;               // full goals walked, >= 1
    float extra = pct - lap;
    int n = sizeof LAPS / sizeof LAPS[0];
    arc(cx, cy, 52, 12, 0, 360, LAPS[(lap - 1) % n]);
    if (extra > 0.005f) {
      // a dark sliver under the lap's leading cap keeps its end readable
      float a = 360 * extra * 0.0174533f;
      circle(cx + 52 * sinf(a) + 2.5f * cosf(a), cy - 52 * cosf(a) + 2.5f * sinf(a), 6.5f, C::SURFACE);
      arc(cx, cy, 52, 12, 0, 360 * extra, LAPS[lap % n]);
    }
  }
  textf(cx, 137, F_G28, C::TEXT, CENTER, "%d%%", (int)(pct * 100 + 0.5f));
  if (g_settings.goal_m % 1000 == 0) textf(cx, 156, F_I12M, C::MUTED, CENTER, "of %d km goal", g_settings.goal_m / 1000);
  else textf(cx, 156, F_I12M, C::MUTED, CENTER, "of %d.%d km goal", g_settings.goal_m / 1000, g_settings.goal_m % 1000 / 100);

  ui::label_caps(174, 92, "TODAY");
  int w = text(174, 134, F_G38, C::TEXT, fmt_km(td.dist_m));
  text(174 + w + 6, 134, F_I18M, C::MUTED, "km");
  textf(174, 160, F_I14M, C::TEXT2, LEFT, "%s · %d session%s", fmt_duration(td.secs), td.sessions, td.sessions == 1 ? "" : "s");
  int streak = history_streak(d0);
  if (streak > 0) {
    char s[32];
    snprintf(s, sizeof s, "%d-day streak", streak);
    int sw = text_width(F_I13S, s);
    rrect(174, 172, sw + 42, 28, 14, C::STREAK_BG);
    ui::icon::flame(191, 186, 15, C::STREAK);
    text(204, 191, F_I13S, C::STREAK, s);
  } else {
    text(174, 191, F_I13M, C::MUTED, "Walk today to start a streak");
  }

  // This calendar week, Monday to Sunday. Days still to come are drawn empty.
  const int32_t mon = d0 - weekday_of(d0);
  float scale = goal * 1.15f;
  for (int i = 0; i < 7; i++) {
    float km = mon + i <= d0 ? history_day(mon + i).dist_m : 0;
    if (km > scale) scale = km;
  }
  const float colw = (408 - 6 * 8) / 7.0f;
  for (int i = 0; i < 7; i++) {
    int32_t d = mon + i;
    bool is_today = d == d0, future = d > d0;
    float m = future ? 0 : history_day(d).dist_m;
    int x = (int)(36 + i * (colw + 8));
    int h = m > 0 ? (int)(m / scale * 30) : 3;
    if (h < 3) h = 3;
    Color c = is_today ? C::ACCENT : (m >= goal ? C::WEEK_DONE : (m > 0 ? C::WEEK_SOME : C::SURFACE2));
    if (future) rrect(x, 236 - h, (int)colw, h, 3, C::SURFACE2, 110);
    else rrect(x, 236 - h, (int)colw, h, 3, c);
    text(x + (int)colw / 2, 253, F_I11S, is_today ? C::TEXT : C::MUTED2, weekday_letter(i), CENTER);
  }

  // Start button
  Programme p;
  if (g_settings.has_last) p = g_settings.last;
  else make_programme(p, PAT_HILLS);
  Rect sb{20, 276, 440, 78};
  rrect(sb.x, sb.y, sb.w, sb.h, 18, C::GO);
  circle(61, 315, 23, C::GO_INK);
  ui::icon::play(63, 315, 20, C::GO);
  textf(98, 309, F_I20B, C::GO_INK, LEFT, "Start %s", p.name);
  textf(98, 331, F_I13M, C::GO_SUB, LEFT, "%d min · %s–%s km/h · ≈ %.1f km", p.total_minutes(), fmt_dk(p.min_speed()),
        fmt_dk(p.max_speed()), p.est_km());
  ui::icon::forward(436, 315, 22, C::GO_INK);
  ui::press_overlay(sb, 18);
  if (ui::clicked(sb)) start_last();

  // Navigation tiles
  struct Tile { const char *label; void (*icon)(float, float, float, Color); Screen to; };
  static const Tile tiles[3] = {
      {"Programmes", ui::icon::bars, Screen::Programmes},
      {"History", ui::icon::calendar, Screen::Stats},
      {"Settings", ui::icon::gear, Screen::Settings},
  };
  for (int i = 0; i < 3; i++) {
    Rect r{20 + i * 150, 368, 140, 92};
    rrect(r.x, r.y, r.w, r.h, 16, C::SURFACE);
    tiles[i].icon(r.x + 70, 400, 26, C::ACCENT);
    text(r.x + 70, 438, F_I14S, C::TEXT, tiles[i].label, CENTER);
    ui::press_overlay(r, 16);
    if (ui::clicked(r)) {
      if (tiles[i].to == Screen::Stats) { g_stats.view = 0; g_stats.sel_day = today(); }
      app_go(tiles[i].to);
    }
  }
}

// --- Programmes ---------------------------------------------------------------------

static int prog_tab = 0;

static void programme_card(const Programme &p, const Rect &r, const char *tag, bool ring) {
  rrect(r.x, r.y, r.w, r.h, 16, C::SURFACE);
  if (ring) rrect_stroke(r.x, r.y, r.w, r.h, 16, 2, C::ACCENT);
  text(r.x + 14, r.y + 27, F_I16B, C::TEXT, p.name);
  if (tag && *tag) ui::label_caps(r.x + r.w - 14, r.y + 26, tag, C::MUTED, RIGHT);
  ProfileStyle s;
  s.base_dk = 15; s.top_dk = p.max_speed() > 40 ? p.max_speed() : 40; s.gap = 3; s.radius = 3;
  draw_profile(p, r.x + 14, r.y + 84, r.w - 28, 40, s);
  textf(r.x + 14, r.y + 106, F_I13M, C::TEXT2, LEFT, "%d min · ≈ %.1f km", p.total_minutes(), p.est_km());
  ui::press_overlay(r, 16);
}

void draw_programmes(uint32_t) {
  header("Programmes", Screen::Home);
  static const char *const tabs[2] = {"Patterns", "Saved"};
  int t = ui::segmented(Rect{262, 18, 198, 48}, tabs, 2, prog_tab);
  if (t >= 0) prog_tab = t;

  for (int i = 0; i < 6; i++) {
    Rect r{20 + (i % 2) * 225, 78 + (i / 2) * 130, 215, 120};
    if (prog_tab == 0) {
      bool last = g_settings.has_last && g_settings.last.pattern == i;
      Programme p;
      if (last) p = g_settings.last;
      else make_programme(p, (uint8_t)i);
      programme_card(p, r, last ? "LAST USED" : pattern_tag(i), last);
      if (ui::clicked(r)) {
        editor_open(p, -1, false);
        app_go(Screen::Editor);
      }
    } else if (g_settings.saved_used[i]) {
      char tag[12];
      snprintf(tag, sizeof tag, "SLOT %d", i + 1);
      programme_card(g_settings.saved[i], r, tag, false);
      if (ui::clicked(r)) {
        editor_open(g_settings.saved[i], i, false);
        app_go(Screen::Editor);
      }
    } else {
      rrect_stroke(r.x, r.y, r.w, r.h, 16, 2, C::SURFACE2);
      textf(r.x + r.w / 2, r.y + 56, F_I14S, C::MUTED, CENTER, "Slot %d is empty", i + 1);
      text(r.x + r.w / 2, r.y + 78, F_I12M, C::MUTED2, "Save from the editor", CENTER);
    }
  }
}
