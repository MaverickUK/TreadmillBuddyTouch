// Wi-Fi: pick a network from a scan, type its password on an on-screen keyboard,
// then connect and set the clock. The details are kept in the Presto's settings.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "app/netsync.h"
#include "app/screens.h"
#include "app/store.h"
#include "hal.h"

using namespace gfx;
using ui::Rect;

Screen g_wifi_back = Screen::Settings;
char g_wifi_pick[33] = {0};

namespace {

constexpr int MAX_ROWS = 6;
hal::NetAp aps[MAX_ROWS];
int ap_count = 0;

// password screen state
char pw[64];
int pw_len = 0;
int layer = 0;          // 0 lower, 1 upper (one-shot shift), 2 symbols
bool shift_lock = false;
bool show_pw = false;
bool connecting = false;
hal::NetError last_error = hal::NetError::None;

void leave_wifi() {
  // From the power-up clock screen, a successful sync means we're done with it.
  if (g_wifi_back == Screen::ClockSet && hal::clock_valid()) app_go(Screen::Home);
  else app_go(g_wifi_back);
}

void connect_now() {
  Settings &s = g_settings;
  strncpy(s.wifi_ssid, g_wifi_pick, sizeof s.wifi_ssid - 1);
  s.wifi_ssid[sizeof s.wifi_ssid - 1] = 0;
  memcpy(s.wifi_pass, pw, sizeof s.wifi_pass);
  s.wifi_pass[sizeof s.wifi_pass - 1] = 0;
  s.wifi_sync = 1;
  settings_save();
  netsync_start(true);
  connecting = true;
  last_error = hal::NetError::None;
}

void open_password(const char *ssid) {
  strncpy(g_wifi_pick, ssid, sizeof g_wifi_pick - 1);
  g_wifi_pick[sizeof g_wifi_pick - 1] = 0;
  // Re-picking the saved network starts from its saved password
  memset(pw, 0, sizeof pw);
  if (!strcmp(ssid, g_settings.wifi_ssid)) strncpy(pw, g_settings.wifi_pass, sizeof pw - 1);
  pw_len = (int)strlen(pw);
  layer = 0;
  shift_lock = false;
  show_pw = false;
  connecting = false;
  last_error = hal::NetError::None;
  app_go(Screen::WifiPassword);
}

void signal_bars(int x, int base, int rssi, Color on) {
  int level = rssi >= -55 ? 4 : rssi >= -67 ? 3 : rssi >= -75 ? 2 : 1;
  for (int i = 0; i < 4; i++) {
    int h = 6 + i * 4;
    rrect(x + i * 6, base - h, 4, h, 2, i < level ? on : C::SURFACE2);
  }
}

}  // namespace

void spinner(int cx, int cy, int r, uint32_t now, Color c) {
  float th = r > 20 ? 6.0f : 3.0f;
  arc((float)cx, (float)cy, (float)r, th, 0, 360, C::SURFACE2);
  float start = fmodf(now * 0.36f, 360.0f);
  float sweep = 70.0f + 50.0f * sinf(now * 0.004f);
  arc((float)cx, (float)cy, (float)r, th, start, sweep, c);
}

void wifi_open(Screen back) {
  g_wifi_back = back;
  ap_count = 0;
  hal::net_scan();
  app_go(Screen::Wifi);
}

// --- network list ---------------------------------------------------------------------

void draw_wifi(uint32_t now) {
  if (ui::back_button(20, 18)) {
    hal::net_cancel();
    leave_wifi();
    return;
  }
  text(78, 50, F_I22B, C::TEXT, "Wi-Fi");
  hal::NetStatus st = hal::net_status();
  bool scanning = st.state == hal::NetState::Scanning;
  ap_count = hal::net_scan_results(aps, MAX_ROWS);

  if (!scanning && !netsync_busy() &&
      ui::outline_button(Rect{360, 22, 100, 44}, 14, C::LINE, C::TEXT, F_I14S, "Scan")) {
    hal::net_scan();
  }
  if (scanning) {
    spinner(410, 44, 10, now);
  }

  if (st.state == hal::NetState::Failed && st.error == hal::NetError::NoHardware) {
    text(240, 230, F_I18B, C::TEXT, "Wi-Fi isn't available", CENTER);
    text(240, 256, F_I14M, C::MUTED, "The radio didn't start, so set the clock by hand.", CENTER);
    return;
  }
  if (ap_count == 0) {
    if (scanning) {
      spinner(240, 220, 30, now);
      text(240, 286, F_I16S, C::TEXT2, "Looking for networks…", CENTER);
    } else if (netsync_busy()) {
      spinner(240, 220, 30, now);
      text(240, 286, F_I16S, C::TEXT2, netsync_status_line(), CENTER);
    } else {
      text(240, 230, F_I18B, C::TEXT, "No networks found", CENTER);
      text(240, 256, F_I14M, C::MUTED, "Tap Scan to look again.", CENTER);
    }
  }

  for (int i = 0; i < ap_count; i++) {
    const hal::NetAp &a = aps[i];
    Rect r{20, 78 + i * 58, 440, 52};
    bool saved = !strcmp(a.ssid, g_settings.wifi_ssid);
    rrect(r.x, r.y, r.w, r.h, 14, C::SURFACE);
    if (saved) rrect_stroke(r.x, r.y, r.w, r.h, 14, 1.5f, C::ACCENT);
    text(36, r.y + 32, F_I16S, C::TEXT, a.ssid);
    int rx = 410;
    if (saved) {
      ui::label_caps(rx - 14, r.y + 31, "SAVED", C::ACCENT, RIGHT);
    } else if (!a.secure) {
      ui::label_caps(rx - 14, r.y + 31, "OPEN", C::MUTED, RIGHT);
    }
    signal_bars(rx, r.y + 36, a.rssi, C::TEXT2);
    ui::press_overlay(r, 14);
    if (ui::clicked(r)) {
      hal::net_cancel();
      if (a.secure) {
        open_password(a.ssid);
      } else {
        strncpy(g_wifi_pick, a.ssid, sizeof g_wifi_pick - 1);
        memset(pw, 0, sizeof pw);
        pw_len = 0;
        connect_now();
        app_go(Screen::WifiPassword);  // shows the connecting state
      }
    }
  }

  // Footer: what's saved and how the last sync went
  if (g_settings.wifi_ssid[0]) {
    text(20, 452, F_I13M, C::MUTED, netsync_status_line());
    if (ui::outline_button(Rect{360, 426, 100, 40}, 12, C::DANGER_LINE, C::DANGER, F_I13S, "Forget")) {
      memset(g_settings.wifi_ssid, 0, sizeof g_settings.wifi_ssid);
      memset(g_settings.wifi_pass, 0, sizeof g_settings.wifi_pass);
      settings_save();
      app_toast("Network forgotten");
    }
  } else {
    text(20, 452, F_I13M, C::MUTED, "Only used to set the clock. Nothing else is sent.");
  }
}

// --- password + keyboard ----------------------------------------------------------------

namespace {

const char *const ROWS_LOWER[4] = {"1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm.-_"};
const char *const ROWS_UPPER[4] = {"1234567890", "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM.-_"};
const char *const ROWS_SYM[4] = {"1234567890", "!@#$%^&*()", "+=[]{}<>;:", "'\"\\|,./?`~"};

constexpr int KEY_W = 43, KEY_GAP = 4, KEY_H = 50, ROW_STEP = 56, KB_TOP = 148;

void type_char(char c) {
  if (pw_len >= (int)sizeof pw - 1) return;
  pw[pw_len++] = c;
  pw[pw_len] = 0;
  if (layer == 1 && !shift_lock) layer = 0;
}

bool key(const Rect &r, const char *label, Color bg, Color fg, FontId f) {
  rrect(r.x, r.y, r.w, r.h, 10, bg);
  text(r.x + r.w / 2, r.y + r.h / 2 + 7, f, fg, label, CENTER);
  ui::press_overlay(r, 10);
  return ui::clicked(r);
}

void draw_keyboard() {
  const char *const *rows = layer == 0 ? ROWS_LOWER : layer == 1 ? ROWS_UPPER : ROWS_SYM;
  for (int row = 0; row < 4; row++) {
    const char *keys = rows[row];
    int n = (int)strlen(keys);
    int total = n * KEY_W + (n - 1) * KEY_GAP;
    int x0 = (480 - total) / 2;
    int y = KB_TOP + row * ROW_STEP;
    for (int i = 0; i < n; i++) {
      char label[2] = {keys[i], 0};
      Rect r{x0 + i * (KEY_W + KEY_GAP), y, KEY_W, KEY_H};
      if (key(r, label, C::SURFACE2, C::TEXT, F_I18M)) type_char(keys[i]);
    }
  }
  // bottom row: shift, symbols, space, backspace, connect
  int y = KB_TOP + 4 * ROW_STEP;
  Rect shift{6, y, 64, KEY_H}, sym{74, y, 64, KEY_H}, space{142, y, 140, KEY_H}, bs{286, y, 64, KEY_H},
      go{354, y, 120, KEY_H};
  bool upper = layer == 1;
  if (key(shift, shift_lock ? "CAPS" : "Shift", upper ? C::ACCENT : C::SURFACE, upper ? C::ACCENT_INK : C::TEXT,
          F_I13S)) {
    if (layer == 2) layer = 1;
    else if (layer == 1 && !shift_lock) shift_lock = true;   // second tap locks
    else if (layer == 1) { layer = 0; shift_lock = false; }
    else layer = 1;
  }
  if (key(sym, layer == 2 ? "abc" : "#+=", C::SURFACE, C::TEXT, F_I14S)) {
    layer = layer == 2 ? 0 : 2;
    shift_lock = false;
  }
  if (key(space, "space", C::SURFACE2, C::MUTED, F_I13M)) type_char(' ');
  if (ui::repeat(bs)) {
    if (pw_len > 0) pw[--pw_len] = 0;
  }
  rrect(bs.x, bs.y, bs.w, bs.h, 10, C::SURFACE);
  ui::icon::back(bs.x + bs.w / 2, bs.y + bs.h / 2, 16, C::TEXT);
  ui::press_overlay(bs, 10);
  if (ui::fill_button(go, 12, C::ACCENT, C::ACCENT_INK, F_I16B, "Connect")) connect_now();
}

}  // namespace

void draw_wifi_password(uint32_t now) {
  if (ui::back_button(20, 18)) {
    if (connecting) hal::net_cancel();
    connecting = false;
    app_go(Screen::Wifi);
    return;
  }
  ui::label_caps(78, 34, connecting ? "CONNECTING TO" : "PASSWORD FOR");
  text(78, 58, F_I20B, C::TEXT, g_wifi_pick);

  hal::NetStatus st = hal::net_status();
  if (connecting) {
    if (st.state == hal::NetState::Synced) {
      connecting = false;
      leave_wifi();
      return;
    }
    if (st.state == hal::NetState::Failed) {
      connecting = false;
      last_error = st.error;
    }
  }

  if (connecting) {
    spinner(240, 220, 42, now);
    const char *msg = st.state == hal::NetState::Querying ? "Getting the time…" : "Joining the network…";
    text(240, 312, F_I18B, C::TEXT, msg, CENTER);
    text(240, 338, F_I14M, C::MUTED, "Usually a few seconds. Wrong passwords take longer.", CENTER);
    if (ui::outline_button(Rect{20, 400, 440, 60}, 16, C::LINE, C::TEXT, F_I16S, "Cancel")) {
      hal::net_cancel();
      connecting = false;
    }
    return;
  }

  // Password field
  Rect field{20, 78, 440, 56};
  rrect(field.x, field.y, field.w, field.h, 14, C::SURFACE);
  rrect_stroke(field.x, field.y, field.w, field.h, 14, 1.5f, last_error != hal::NetError::None ? C::DANGER : C::ACCENT);
  char shown[64 * 3 + 1];
  if (show_pw) {
    strcpy(shown, pw);
  } else {
    int o = 0;
    for (int i = 0; i < pw_len; i++) { memcpy(shown + o, "•", 3); o += 3; }
    shown[o] = 0;
  }
  // Long passwords: show the end, where the typing is
  const char *vis = shown;
  while (text_width(F_I18M, vis) > 330 && *vis) {
    vis++;
    while ((*vis & 0xC0) == 0x80) vis++;  // skip UTF-8 continuation bytes
  }
  int tw = text(36, 113, F_I18M, C::TEXT, vis);
  if ((now / 500) % 2 == 0) rect(38 + tw, 92, 2, 28, C::ACCENT);
  if (!pw_len) text(36, 113, F_I18M, C::DIM, "Password");
  if (ui::outline_button(Rect{386, 86, 66, 40}, 10, C::LINE, C::TEXT2, F_I13S, show_pw ? "Hide" : "Show"))
    show_pw = !show_pw;

  if (last_error != hal::NetError::None) {
    textf(20, 466, F_I14S, C::DANGER, LEFT, "%s - check it and try again", net_error_text(last_error));
  }
  draw_keyboard();
}
