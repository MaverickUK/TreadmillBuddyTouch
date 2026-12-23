// Screenshot simulator: drives the real app code through a scripted walk-through
// and writes each screen as a PPM image (tools/sim/render.py converts to PNG).
#include <stdio.h>
#include <string.h>

#include "app/app.h"
#include "app/clock.h"
#include "app/netsync.h"
#include "app/screens.h"
#include "app/dates.h"
#include "app/history.h"
#include "app/session.h"
#include "app/store.h"
#include "gfx/canvas.h"
#include "sim.h"
#include "ui/ui.h"

static uint16_t fb[480 * 480];
static int peak_ops = 0, peak_text = 0, overflows = 0;
static char peak_ops_screen[24], peak_text_screen[24];
static const char *out_dir = ".";

static void frame(bool down = false, int x = 0, int y = 0, uint32_t step = 33) {
  sim::now_ms += step;
  ui::input(down, x, y, sim::now_ms);
  app_frame(sim::now_ms);
  gfx::end_frame(fb);
  const gfx::Stats &st = gfx::stats();
  if (st.overflow) { printf("  ! display list overflow on %s\n", app_screen_name()); overflows++; }
  if (st.ops > peak_ops) { peak_ops = st.ops; snprintf(peak_ops_screen, sizeof peak_ops_screen, "%s", app_screen_name()); }
  if (st.text_bytes > peak_text) { peak_text = st.text_bytes; snprintf(peak_text_screen, sizeof peak_text_screen, "%s", app_screen_name()); }
}

static void run(uint32_t ms) {
  uint32_t end = sim::now_ms + ms;
  while (sim::now_ms < end) frame(false, 0, 0, 100);
}

static void tap(int x, int y) {
  frame(true, x, y);
  frame(true, x, y);
  frame(false, x, y);
  frame();
}

static void shot(const char *name) {
  frame();
  char path[256];
  snprintf(path, sizeof path, "%s/%s.ppm", out_dir, name);
  FILE *f = fopen(path, "wb");
  fprintf(f, "P6\n480 480\n255\n");
  for (int i = 0; i < 480 * 480; i++) {
    uint16_t v = (uint16_t)((fb[i] >> 8) | (fb[i] << 8));
    uint8_t rgb[3] = {(uint8_t)(((v >> 11) & 31) * 255 / 31), (uint8_t)(((v >> 5) & 63) * 255 / 63), (uint8_t)((v & 31) * 255 / 31)};
    fwrite(rgb, 1, 3, f);
  }
  fclose(f);
  const gfx::Stats &st = gfx::stats();
  printf("%-22s ops=%3d text=%4d render=%s\n", name, st.ops, st.text_bytes, app_screen_name());
}

static void seed_history(int32_t today) {
  // A plausible month of walks so the charts have something to show
  static const float km[] = {3.2f, 2.8f, 0, 3.5f, 1.6f, 3.0f, 3.3f, 2.2f, 3.1f, 2.6f, 3.4f, 0, 3.0f, 3.2f};
  int n = sizeof km / sizeof km[0];
  for (int i = 40; i >= 1; i--) {
    float k = km[(40 - i) % n];
    if (i > n) k *= 0.8f;
    if (k == 0) continue;
    SessionRecord r{};
    r.start = (uint32_t)((int64_t)(today - i) * 86400 + 19 * 3600);
    r.dist_m = (uint16_t)(k * 1000);
    r.dur_s = (uint16_t)(k / 2.9f * 3600);
    r.avg_dk = 29;
    r.max_dk = 35;
    r.kcal = (uint16_t)(k * 65);
    strncpy(r.name, "Hills", sizeof r.name);
    log_append(r);
  }
  SessionRecord r{};
  r.start = (uint32_t)((int64_t)today * 86400 + 8 * 3600);
  r.dist_m = 2410;
  r.dur_s = 41 * 60;
  r.avg_dk = 35;
  r.kcal = 150;
  strcpy(r.name, "Wander");
  log_append(r);
  history_load();
}

int main(int argc, char **argv) {
  if (argc > 1) out_dir = argv[1];
  memset(sim::flash, 0xFF, sizeof sim::flash);
  sim::now_ms = 1000;

  app_init();
  shot("00_clock_set");
  // confirm the pre-filled clock after setting it to the mock-up's date
  int64_t target = (int64_t)days_from_civil(2026, 12, 15) * 86400 + 21 * 3600 + 54 * 60;
  local_set(target);
  extern int64_t g_clock_edit;
  g_clock_edit = target;
  tap(240, 424);
  seed_history((int32_t)(target / 86400));

  shot("01_home");
  tap(90, 414);  // Programmes
  shot("02_programmes");
  tap(410, 42);  // "Saved" tab
  shot("02b_programmes_saved");
  tap(330, 42);
  tap(352, 138);  // Rolling Hills card
  shot("03_editor");
  tap(240, 300);  // tap a bar in the middle
  tap(424, 416);  // more -> segment sheet
  shot("04_segment");
  tap(408, 427);  // done
  tap(70, 100);   // duration chip
  shot("03b_editor_duration");
  tap(70, 100);
  tap(400, 42);   // Start
  run(1500);
  shot("05_starting");
  run(8000);
  shot("05b_running");
  // pick a later segment on the strip and raise its planned speed
  tap(400, 240);
  tap(412, 406);
  tap(412, 406);
  shot("05c_walk_pick_segment");
  run(9000);  // the pick lets go after 8 s without a touch
  shot("05d_walk_pick_released");
  // jump to just before the first segment boundary
  run(5 * 60 * 1000 - 18000);
  shot("06_countdown");
  tap(128, 428);  // stay
  run(3000);
  tap(240, 406);  // pause
  run(42000);
  shot("07_paused");
  tap(128, 428);  // end & save
  shot("08_complete");
  tap(352, 426);  // done
  shot("01b_home_after");
  {
    // a long walk later today takes the goal ring past 100%
    SessionRecord r{};
    r.start = (uint32_t)(local_now() - 3600);
    r.dist_m = 8200;
    r.dur_s = 2 * 3600;
    r.avg_dk = 41;
    strcpy(r.name, "Steady");
    log_append(r);
    history_load();
    run(100);
    shot("01c_home_over_goal");
  }
  tap(240, 414);  // history
  shot("09_week");
  tap(350, 42);   // month
  shot("10_month");
  tap(424, 42);   // year
  shot("10b_year");
  tap(44, 42);    // back
  tap(390, 414);  // settings
  shot("11_settings");
  for (int t = 1; t < 7; t++) {
    tap(84, 103 + t * 56);
    char name[32];
    snprintf(name, sizeof name, "11_settings_%d", t);
    shot(name);
  }

  // --- Wi-Fi: Settings > Clock > Wi-Fi > pick > password > connect ---
  tap(84, 103 + 4 * 56);       // Clock tab
  tap(310, 162);               // Wi-Fi row
  shot("12_wifi_scanning");
  run(1500);
  shot("12b_wifi_list");
  tap(240, 104);               // HomeNet
  // type "Ab#3": shift, a, #+=, #, 3, abc
  tap(38, 397); tap(50, 283);  // Shift, then 'A'
  tap(200, 227); tap(250, 227); tap(60, 171);  // t, y, 1
  shot("13_wifi_password");
  tap(419, 106);               // Show
  shot("13b_wifi_password_shown");
  tap(106, 397);               // #+=
  shot("13c_wifi_symbols");
  tap(106, 397);               // abc
  tap(414, 397);               // Connect
  run(500);
  shot("14_wifi_connecting");
  run(3000);
  shot("15_settings_clock_synced");

  // --- power-up with Wi-Fi saved: waits for the internet time, then Home ---
  sim::clock_ok = false;
  sim::net_time = target + 120;
  app_init();
  netsync_start(false);  // on the device app_frame does this a few frames after power-up
  run(300);
  shot("16_clock_waiting");
  run(3500);
  shot("17_home_after_sync");

  // --- power-up where Wi-Fi fails: falls back to setting it by hand ---
  sim::clock_ok = false;
  sim::net_fail = hal::NetError::BadPassword;
  app_init();
  netsync_start(false);
  run(300);
  run(2000);
  shot("18_clock_wifi_failed");
  sim::net_fail = hal::NetError::None;

  // --- idle: dim, then the screen fully off; a waking tap presses nothing ---
  int bad = 0;
  {
    local_set(target);
    app_go(Screen::Home);
    run(100);
    int tones0 = sim::tones;
    tap(390, 414);  // Settings tile
    if (app_screen() != Screen::Settings || sim::tones == tones0) {
      printf("  ! tap sound: screen=%s tones=%d\n", app_screen_name(), sim::tones - tones0);
      bad++;
    }
    tap(44, 42);    // back to Home
    run(6 * 60 * 1000);
    uint8_t dim = sim::backlight_pct;
    run(10 * 60 * 1000);
    uint8_t off = sim::backlight_pct;
    tones0 = sim::tones;
    tap(390, 414);  // wakes it; must not open Settings or click
    bool ok = dim == 8 && off == 0 && sim::backlight_pct == g_settings.brightness && app_screen() == Screen::Home &&
              sim::tones == tones0;
    printf("idle backlight: dim=%d off=%d woke=%d screen=%s %s\n", dim, off, sim::backlight_pct, app_screen_name(),
           ok ? "ok" : "FAILED");
    if (!ok) bad++;
  }

  // --- time zone rules ---
  struct { int zone; int y, m, d, hh, mm; int expect; } cases[] = {
      {0, 2026, 3, 29, 0, 59, 0},      {0, 2026, 3, 29, 1, 0, 3600},   // UK: BST starts 01:00 UTC
      {0, 2026, 10, 25, 0, 59, 3600},  {0, 2026, 10, 25, 1, 0, 0},     // and ends 01:00 UTC
      {0, 2026, 12, 15, 12, 0, 0},     {0, 2026, 7, 1, 12, 0, 3600},
      {3, 2026, 7, 1, 12, 0, 7200},    {3, 2026, 1, 1, 12, 0, 3600},   // Central Europe
      {6, 2026, 3, 8, 6, 59, -18000},  {6, 2026, 3, 8, 7, 0, -14400},  // US Eastern: 2nd Sun Mar 02:00 EST
      {6, 2026, 11, 1, 5, 59, -14400}, {6, 2026, 11, 1, 6, 0, -18000}, // 1st Sun Nov 02:00 EDT
      {13, 2026, 1, 15, 0, 0, 39600},  {13, 2026, 6, 15, 0, 0, 36000}, // Sydney
  };
  for (auto &c : cases) {
    int64_t utc = (int64_t)days_from_civil(c.y, c.m, c.d) * 86400 + c.hh * 3600 + c.mm * 60;
    int got = tz_offset_s(c.zone, utc);
    if (got != c.expect) {
      printf("  ! tz %d %04d-%02d-%02d %02d:%02d: offset %d, expected %d\n", c.zone, c.y, c.m, c.d, c.hh, c.mm, got, c.expect);
      bad++;
    }
  }
  printf("time zone checks: %d failed\n", bad);
  printf("peak display list: %d ops (%s), %d text bytes (%s)\n", peak_ops, peak_ops_screen, peak_text, peak_text_screen);
  printf("RF presses: start=%d stop=%d up=%d down=%d\n", sim::rf_count[0], sim::rf_count[1], sim::rf_count[2], sim::rf_count[3]);
  // non-zero exit so CI fails on a broken time zone rule or an overflowing screen
  return (bad || overflows) ? 1 : 0;
}
