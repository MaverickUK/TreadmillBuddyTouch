// Settings: category rail on the left, rows with inline steppers on the right.
#include <stdio.h>
#include <string.h>

#include "app/clock.h"
#include "app/app.h"
#include "app/dates.h"
#include "app/history.h"
#include "app/netsync.h"
#include "app/screens.h"
#include "app/store.h"
#include "app/treadmill.h"
#include "hal.h"

using namespace gfx;
using ui::Rect;

int g_settings_tab = 0;
static uint32_t clear_armed_at = 0;

static int row_y(int i) { return 78 + i * 58; }

// A row with a value and -/+ buttons. Returns -1, 0 or +1.
static int step_row(int i, const char *label, const char *value) {
  int y = row_y(i);
  rrect(160, y, 300, 52, 14, C::SURFACE);
  text(174, y + 31, F_I14M, C::TEXT2, label);
  text(352, y + 32, F_G16, C::TEXT, value, RIGHT);
  int d = 0;
  if (ui::step_button(Rect{360, y + 6, 44, 40}, false, C::SURFACE2, 10)) d = -1;
  if (ui::step_button(Rect{410, y + 6, 44, 40}, true, C::SURFACE2, 10)) d = 1;
  return d;
}

static bool toggle_row(int i, const char *label, bool on, const char *on_text = "On", const char *off_text = "Off") {
  int y = row_y(i);
  Rect r{160, y, 300, 52};
  rrect(r.x, r.y, r.w, r.h, 14, C::SURFACE);
  text(174, y + 31, F_I14M, C::TEXT2, label);
  text(384, y + 31, F_I13S, on ? C::TEXT : C::MUTED, on ? on_text : off_text, RIGHT);
  rrect(396, y + 14, 50, 24, 12, on ? C::ACCENT : C::SURFACE2);
  circle(on ? 434 : 408, y + 26, 9, on ? C::ACCENT_INK : C::MUTED);
  ui::press_overlay(r, 14);
  return ui::clicked(r);
}

template <typename T>
static bool adjust(T &v, int d, int step, int lo, int hi) {
  if (!d) return false;
  int n = (int)v + d * step;
  if (n < lo) n = lo;
  if (n > hi) n = hi;
  if (n == (int)v) return false;
  v = (T)n;
  settings_touch();
  return true;
}

static void tab_treadmill() {
  Settings &s = g_settings;
  char b[24];
  snprintf(b, sizeof b, "%s km/h", fmt_dk(s.tap_dk));
  adjust(s.tap_dk, step_row(0, "Speed per tap", b), 1, 1, 10);
  snprintf(b, sizeof b, "%s km/h", fmt_dk(s.start_dk));
  adjust(s.start_dk, step_row(1, "Start speed", b), 1, 0, 30);
  snprintf(b, sizeof b, "%d s", s.start_delay_s);
  adjust(s.start_delay_s, step_row(2, "Start delay", b), 1, 0, 20);
  snprintf(b, sizeof b, "%d×", s.rf_repeats);
  adjust(s.rf_repeats, step_row(3, "Signal repeats", b), 1, 1, 20);

  int y = row_y(4);
  rrect(160, y, 300, 96, 14, C::SURFACE);
  ui::label_caps(174, y + 22, "TEST REMOTE SIGNALS");
  struct B { const char *label; hal::RfCode code; };
  static const B btn[4] = {{"Start", hal::RfCode::Start}, {"Stop", hal::RfCode::Stop}, {"+", hal::RfCode::SpeedUp}, {"−", hal::RfCode::SpeedDown}};
  for (int i = 0; i < 4; i++) {
    Rect r{174 + i * 70, y + 34, 64, 50};
    if (ui::outline_button(r, 12, C::LINE, C::TEXT, i < 2 ? F_I14S : F_I20B, btn[i].label)) g_treadmill.raw(btn[i].code);
  }
}

static void tab_speeds() {
  Settings &s = g_settings;
  char b[24];
  snprintf(b, sizeof b, "%s km/h", fmt_dk(s.min_dk));
  adjust(s.min_dk, step_row(0, "Lowest speed", b), 1, 5, s.max_dk - 1);
  snprintf(b, sizeof b, "%s km/h", fmt_dk(s.max_dk));
  adjust(s.max_dk, step_row(1, "Highest speed", b), 1, s.min_dk + 1, 160);
  snprintf(b, sizeof b, "%d ms", s.gap_ms);
  adjust(s.gap_ms, step_row(2, "Tap gap", b), 50, 50, 2000);
  text(160, row_y(3) + 22, F_I13M, C::MUTED, "Programmes and live nudges stay inside");
  text(160, row_y(3) + 42, F_I13M, C::MUTED, "these limits.");
}

static void tab_alerts() {
  Settings &s = g_settings;
  static const uint8_t opts[] = {0, 3, 5, 10, 15};
  int idx = 0;
  for (int i = 0; i < 5; i++) if (opts[i] == s.countdown_s) idx = i;
  char b[24];
  if (s.countdown_s) snprintf(b, sizeof b, "%d s", s.countdown_s); else snprintf(b, sizeof b, "Off");
  int d = step_row(0, "Change warning", b);
  if (d && idx + d >= 0 && idx + d < 5) { s.countdown_s = opts[idx + d]; settings_touch(); }
  if (toggle_row(1, "Chime", s.chime)) {
    s.chime = !s.chime;
    settings_touch();
    if (s.chime) hal::tone(1760, 120);
  }
  if (toggle_row(2, "Back LEDs", s.led_mode, "Speed", "Off")) { s.led_mode = !s.led_mode; settings_touch(); }
  snprintf(b, sizeof b, "%d%%", s.led_level);
  adjust(s.led_level, step_row(3, "LED brightness", b), 10, 10, 100);
  if (toggle_row(4, "Tap sound", s.tap_sound)) { s.tap_sound = !s.tap_sound; settings_touch(); }
}

static void tab_goals() {
  Settings &s = g_settings;
  char b[24];
  snprintf(b, sizeof b, "%s km", fmt_dk(s.goal_m / 100));
  adjust(s.goal_m, step_row(0, "Daily goal", b), 500, 500, 30000);
  snprintf(b, sizeof b, "%d kg", s.weight_kg);
  adjust(s.weight_kg, step_row(1, "Body weight", b), 1, 30, 250);
  text(160, row_y(2) + 22, F_I13M, C::MUTED, "Weight is only used to estimate energy.");
}

static void tab_clock(uint32_t now_ms) {
  Settings &s = g_settings;

  // Time zone (summer time follows automatically)
  int d = step_row(0, "Zone", tz_get(s.tz).name);
  if (d && s.tz + d >= 0 && s.tz + d < tz_count()) {
    s.tz = (uint8_t)(s.tz + d);
    settings_touch();
  }

  // Network
  int y = row_y(1);
  Rect r{160, y, 300, 52};
  rrect(r.x, r.y, r.w, r.h, 14, C::SURFACE);
  text(174, y + 31, F_I14M, C::TEXT2, "Wi-Fi");
  text(426, y + 31, F_I14S, s.wifi_ssid[0] ? C::TEXT : C::ACCENT, s.wifi_ssid[0] ? s.wifi_ssid : "Add network", RIGHT);
  ui::icon::forward(442, y + 26, 12, C::MUTED);
  ui::press_overlay(r, 14);
  if (ui::clicked(r)) wifi_open(Screen::Settings);

  // Sync now
  y = row_y(2);
  bool busy = netsync_busy();
  if (busy) {
    rrect(160, y, 300, 52, 14, C::SURFACE);
    spinner(186, y + 26, 9, now_ms);
    text(206, y + 31, F_I14S, C::TEXT2, "Syncing…");
  } else if (ui::outline_button(Rect{160, y, 300, 52}, 14, C::LINE, s.wifi_ssid[0] ? C::TEXT : C::DIM, F_I14S,
                                "Sync clock now") && s.wifi_ssid[0]) {
    netsync_start(true);
  }

  // By hand
  int64_t now = local_now();
  DateTime t = split_time(now);
  char b[24];
  snprintf(b, sizeof b, "%d %s", t.day, month_short(t.month));
  d = step_row(3, "Date", b);
  if (d) local_set(now + d * 86400);
  int d2 = step_row(4, "Hour", (snprintf(b, sizeof b, "%d %s", hour12(t.hour), ampm(t.hour)), b));
  if (d2) local_set(now + d2 * 3600);
  int d3 = step_row(5, "Minute", (snprintf(b, sizeof b, "%02d", t.minute), b));
  if (d3) local_set(now + d3 * 60 - t.second);
  if (d || d2 || d3) { s.last_epoch = (uint32_t)local_now(); settings_touch(); }

  text(160, 450, F_I13M, C::MUTED, netsync_status_line());
}

static void tab_display(uint32_t now) {
  Settings &s = g_settings;
  char b[24];
  snprintf(b, sizeof b, "%d%%", s.brightness);
  if (adjust(s.brightness, step_row(0, "Brightness", b), 10, 10, 100)) hal::backlight(s.brightness);
  static const uint8_t opts[] = {0, 1, 2, 5, 10, 30};
  int idx = 0;
  for (int i = 0; i < 6; i++) if (opts[i] == s.dim_min) idx = i;
  if (s.dim_min) snprintf(b, sizeof b, "%d min", s.dim_min); else snprintf(b, sizeof b, "Never");
  int d = step_row(1, "Dim when idle", b);
  if (d && idx + d >= 0 && idx + d < 6) { s.dim_min = opts[idx + d]; settings_touch(); }

  // Fully off only when no walk is in progress (see app.cpp)
  static const uint8_t off_opts[] = {0, 5, 10, 15, 30, 60};
  idx = 0;
  for (int i = 0; i < 6; i++) if (off_opts[i] == s.off_min) idx = i;
  if (s.off_min) snprintf(b, sizeof b, "%d min", s.off_min); else snprintf(b, sizeof b, "Never");
  d = step_row(2, "Off when idle", b);
  if (d && idx + d >= 0 && idx + d < 6) { s.off_min = off_opts[idx + d]; settings_touch(); }

  bool armed = clear_armed_at && now - clear_armed_at < 4000;
  Rect r{160, row_y(3), 300, 52};
  if (ui::outline_button(r, 14, C::DANGER_LINE, C::DANGER, F_I14S, armed ? "Tap again to erase all history" : "Clear walking history")) {
    if (armed) {
      log_clear();
      history_load();
      clear_armed_at = 0;
      app_toast("History cleared");
    } else {
      clear_armed_at = now;
    }
  }
}

// Hardware checks: piezo and rear LEDs.
static void test_buttons(int y, const char *caps, const char *const *labels, int n, int rows, int *hit,
                         int selected = -1) {
  rrect(160, y, 300, 34 + rows * 56 + 6, 14, C::SURFACE);
  ui::label_caps(174, y + 22, caps);
  *hit = -1;
  for (int i = 0; i < n; i++) {
    Rect r{174 + (i % 4) * 70, y + 34 + (i / 4) * 56, 64, 50};
    bool sel = i == selected;
    if (sel) rrect(r.x, r.y, r.w, r.h, 12, C::ACCENT);
    if (ui::outline_button(r, 12, sel ? C::ACCENT : C::LINE, sel ? C::ACCENT_INK : C::TEXT, F_I13S, labels[i])) *hit = i;
  }
}

static void tab_test() {
  static const char *const tones[4] = {"Beep", "Warn", "Done", "Sweep"};
  int hit;
  test_buttons(row_y(0), "BUZZER", tones, 4, 1, &hit);
  switch (hit) {
    case 0: hal::tone(1760, 200); break;
    case 1: hal::tone(1760, 90); hal::tone(0, 60); hal::tone(1760, 90); break;
    case 2: hal::tone(1568, 120); hal::tone(2093, 120); hal::tone(2637, 220); break;
    case 3:
      for (int f = 500; f <= 4000; f += 250) hal::tone((uint16_t)f, 110);
      break;
  }

  static const char *const leds[8] = {"Red", "Green", "Blue", "White", "Rainbow", "Chase", "Off", ""};
  int sel = (int)app_led_test_active() - 1;
  test_buttons(row_y(0) + 104, "REAR LEDS", leds, 7, 2, &hit, sel == 6 ? -1 : sel);
  if (hit >= 0 && hit < 6) app_led_test((LedTest)(hit + 1));
  if (hit == 6) app_led_test(LedTest::None);

  int y = row_y(0) + 104 + 158 + 22;
  text(160, y, F_I13M, C::MUTED, "LED patterns run for 8 s at the LED");
  text(160, y + 20, F_I13M, C::MUTED, "brightness set under Alerts. Chimes play");
  text(160, y + 40, F_I13M, C::MUTED, "even when Chime is switched off.");
}

void draw_settings(uint32_t now) {
  header("Settings", Screen::Home);
  text(460, 48, F_I12M, C::MUTED, "v2.2 · Presto", RIGHT);
  static const char *const tabs[7] = {"Treadmill", "Speeds", "Alerts", "Goals", "Clock", "Display", "Test"};
  for (int i = 0; i < 7; i++) {
    Rect r{20, 78 + i * 56, 128, 50};
    bool sel = i == g_settings_tab;
    if (sel) rrect(r.x, r.y, r.w, r.h, 14, C::ACCENT);
    text(r.x + 14, r.y + 30, F_I14S, sel ? C::ACCENT_INK : C::TEXT2, tabs[i]);
    if (!sel) ui::press_overlay(r, 14);
    if (ui::clicked(r)) g_settings_tab = i;
  }
  switch (g_settings_tab) {
    case 0: tab_treadmill(); break;
    case 1: tab_speeds(); break;
    case 2: tab_alerts(); break;
    case 3: tab_goals(); break;
    case 4: tab_clock(now); break;
    case 5: tab_display(now); break;
    default: tab_test(); break;
  }
}
