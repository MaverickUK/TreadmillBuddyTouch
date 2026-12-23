#include "app/app.h"

#include <math.h>
#include <string.h>

#include "app/dates.h"
#include "app/history.h"
#include "app/netsync.h"
#include "app/screens.h"
#include "app/session.h"
#include "app/store.h"
#include "app/treadmill.h"
#include "hal.h"

using namespace gfx;

namespace {

Screen screen = Screen::Home;

// Touch click: a few cycles of a low-ish tone at a gentle drive level.
constexpr uint16_t TAP_HZ = 1200;
constexpr uint16_t TAP_US = 1000;
constexpr uint8_t TAP_DUTY = 10;
char toast_msg[64];
uint32_t toast_until = 0;
uint32_t last_frame = 0;
enum Backlight : uint8_t { BL_ON, BL_DIM, BL_OFF };
Backlight bl_state = BL_ON;
uint32_t done_at = 0;

const char *const NAMES[] = {"clock", "home", "programmes", "editor", "segment", "walk", "complete", "stats", "settings", "wifi", "wifi_password"};

void draw_toast(uint32_t now) {
  if ((int32_t)(toast_until - now) <= 0) return;
  int w = text_width(F_I14S, toast_msg) + 40;
  if (w > 440) w = 440;
  int x = 240 - w / 2;
  rrect(x, 404, w, 44, 22, C::SURFACE2, 245);
  rrect_stroke(x, 404, w, 44, 22, 1, C::LINE);
  text(240, 431, F_I14S, C::TEXT, toast_msg, CENTER);
}

LedTest led_test = LedTest::None;
uint32_t led_test_until = 0;

// Returns true while a test pattern owns the LEDs.
bool led_test_frame(uint32_t now) {
  if (led_test == LedTest::None) return false;
  if ((int32_t)(now - led_test_until) >= 0) { led_test = LedTest::None; return false; }
  float level = g_settings.led_level / 100.0f;
  auto scale = [level](uint32_t c) {
    return (uint32_t)(((c >> 16) & 0xFF) * level) << 16 | (uint32_t)(((c >> 8) & 0xFF) * level) << 8 |
           (uint32_t)((c & 0xFF) * level);
  };
  uint32_t px[7];
  for (int i = 0; i < 7; i++) {
    uint32_t c = 0;
    switch (led_test) {
      case LedTest::Red: c = 0xFF0000; break;
      case LedTest::Green: c = 0x00FF00; break;
      case LedTest::Blue: c = 0x0000FF; break;
      case LedTest::White: c = 0xFFFFFF; break;
      case LedTest::Rainbow: {
        float h = fmodf(now * 0.0004f + i / 7.0f, 1.0f) * 6.0f;
        int k = (int)h;
        float f = h - k;
        uint8_t up = (uint8_t)(255 * f), dn = (uint8_t)(255 * (1 - f));
        static const int r_[6] = {2, 1, 0, 0, 3, 2}, g_[6] = {3, 2, 2, 1, 0, 0}, b_[6] = {0, 0, 3, 2, 2, 1};
        auto v = [&](int sel) { return sel == 2 ? 255 : sel == 3 ? up : sel == 1 ? dn : 0; };
        c = (uint32_t)v(r_[k]) << 16 | (uint32_t)v(g_[k]) << 8 | (uint32_t)v(b_[k]);
        break;
      }
      case LedTest::Chase: c = (int)((now / 120) % 7) == i ? 0x4CC9F0 : 0; break;
      default: break;
    }
    px[i] = scale(c);
  }
  hal::leds_each(px, 7);
  return true;
}

void update_leds(uint32_t now) {
  if (led_test_frame(now)) return;
  const Settings &s = g_settings;
  uint32_t rgb = 0;
  float level = s.led_level / 100.0f;
  const Session &ss = g_session;
  if (s.led_mode) {
    switch (ss.state) {
      case SessionState::Running:
        if (ss.countdown && ss.countdown_next >= 0) {
          rgb = speed_rgb888(ss.plan.speed[ss.countdown_next]);
          level *= 0.35f + 0.65f * (0.5f + 0.5f * sinf(now * 0.0126f));  // ~2Hz pulse
        } else {
          rgb = speed_rgb888(g_treadmill.speed());
        }
        break;
      case SessionState::Starting:
        rgb = 0x4CC9F0;
        level *= 0.3f + 0.7f * (0.5f + 0.5f * sinf(now * 0.006f));
        break;
      case SessionState::Paused:
        rgb = 0xF4C542;
        level *= 0.35f;
        break;
      case SessionState::Done:
        if (now - done_at < 15000) rgb = 0x3DDC84;
        break;
      default:
        break;
    }
  }
  uint8_t r = (uint8_t)(((rgb >> 16) & 0xFF) * level);
  uint8_t g = (uint8_t)(((rgb >> 8) & 0xFF) * level);
  uint8_t b = (uint8_t)((rgb & 0xFF) * level);
  hal::leds(r, g, b);
}

// Idle dimming, then the screen fully off. Never while the belt is moving; a
// paused walk can dim but stays visible, so it isn't forgotten mid-session.
void update_backlight() {
  const Settings &s = g_settings;
  SessionState st = g_session.state;
  bool walking = st == SessionState::Running || st == SessionState::Starting;
  bool in_session = walking || st == SessionState::Paused;
  uint32_t idle = ui::idle_ms();
  Backlight want = BL_ON;
  if (!walking) {
    if (s.off_min && !in_session && idle > s.off_min * 60000u) want = BL_OFF;
    else if (s.dim_min && idle > s.dim_min * 60000u) want = BL_DIM;
  }
  if (want == bl_state) return;
  if (want == BL_ON) ui::consume();  // the waking touch shouldn't press anything
  bl_state = want;
  hal::backlight(want == BL_OFF ? 0 : want == BL_DIM ? 8 : s.brightness);
}

}  // namespace

void app_led_test(LedTest t) {
  led_test = t;
  led_test_until = hal::millis() + 8000;
  if (t == LedTest::None) led_test_until = hal::millis();
}

LedTest app_led_test_active() { return led_test; }

Screen app_screen() { return screen; }
const char *app_screen_name() { return NAMES[(int)screen]; }

void app_go(Screen s) {
  screen = s;
  ui::consume();
}

void app_toast(const char *msg) {
  strncpy(toast_msg, msg, sizeof toast_msg - 1);
  toast_msg[sizeof toast_msg - 1] = 0;
  toast_until = hal::millis() + 2600;
}

void app_init() {
  store_init();
  settings_load();
  session_recover_checkpoint();
  history_load();
  hal::backlight(g_settings.brightness);
  if (hal::clock_valid()) {
    screen = Screen::Home;
  } else {
    g_clock_edit = g_settings.last_epoch ? g_settings.last_epoch : (int64_t)days_from_civil(2026, 1, 1) * 86400 + 8 * 3600;
    screen = Screen::ClockSet;
  }
  last_frame = hal::millis();
}

void app_frame(uint32_t now) {
  uint32_t dt = now - last_frame;
  last_frame = now;
  if (dt > 1000) dt = 1000;

  // Start the first clock sync once a frame is on screen: powering the radio up
  // takes about half a second.
  static int frames_shown = 0;
  if (frames_shown < 3 && ++frames_shown == 3) netsync_init();
  netsync_frame(now);

  g_treadmill.tick(now);
  SessionState before = g_session.state;
  session_tick(now, dt);
  if (before != SessionState::Done && g_session.state == SessionState::Done) {
    done_at = now;
    if (screen == Screen::Walk) app_go(Screen::Complete);
  }
  settings_tick(now);
  hal::tone_update();
  update_backlight();
  update_leds(now);

  // Leave the summary after a few idle minutes
  if (screen == Screen::Complete && ui::idle_ms() > 180000 && now - done_at > 180000) {
    g_session.state = SessionState::None;
    app_go(Screen::Home);
  }

  begin_frame(C::BG);
  switch (screen) {
    case Screen::ClockSet: draw_clock_set(now); break;
    case Screen::Home: draw_home(now); break;
    case Screen::Programmes: draw_programmes(now); break;
    case Screen::Editor: draw_editor(now); break;
    case Screen::Segment: draw_segment(now); break;
    case Screen::Walk: draw_walk(now); break;
    case Screen::Complete: draw_complete(now); break;
    case Screen::Stats: draw_stats(now); break;
    case Screen::Settings: draw_settings(now); break;
    case Screen::Wifi: draw_wifi(now); break;
    case Screen::WifiPassword: draw_wifi_password(now); break;
  }
  draw_toast(now);
  // Audible feedback for a press on a control (read every frame so it clears)
  if (ui::take_press_sound() && g_settings.tap_sound) hal::click(TAP_HZ, TAP_US, TAP_DUTY);
}
