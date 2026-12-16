// Programme editor (tap a bar, nudge its speed) and the segment sheet.
#include <stdio.h>
#include <string.h>

#include "app/screens.h"
#include "app/session.h"
#include "app/store.h"
#include "hal.h"

using namespace gfx;
using ui::Rect;

EditorState g_ed;

static const uint8_t BLOCKS[] = {1, 2, 3, 4, 5, 6, 8, 10, 12, 15, 20, 30};

void editor_open(const Programme &p, int slot, bool live) {
  g_ed.p = p;
  g_ed.slot = slot;
  g_ed.live = live;
  g_ed.panel = 0;
  g_ed.locked = live ? g_session.seg + 1 : 0;
  g_ed.sel = live ? (g_ed.locked < p.count ? g_ed.locked : p.count - 1) : 0;
}

static bool editable(int i) { return i >= g_ed.locked && i < g_ed.p.count; }

static void regenerate() {
  bool had_edits = g_ed.p.edited;
  generate(g_ed.p);
  if (g_ed.sel >= g_ed.p.count) g_ed.sel = g_ed.p.count - 1;
  if (had_edits) app_toast("Pattern rebuilt - hand edits replaced");
}

static void save_programme() {
  Settings &s = g_settings;
  int slot = g_ed.slot;
  if (slot < 0) {
    for (int i = 0; i < SAVED_SLOTS; i++) if (!s.saved_used[i]) { slot = i; break; }
  }
  if (slot < 0) {
    app_toast("All 6 slots are full - delete one first");
    return;
  }
  s.saved[slot] = g_ed.p;
  s.saved_used[slot] = 1;
  g_ed.slot = slot;
  settings_save();
  char msg[40];
  snprintf(msg, sizeof msg, "Saved to slot %d", slot + 1);
  app_toast(msg);
}

static bool chip(int x, int w, bool active, void (*ic)(float, float, float, Color), const char *label) {
  Rect r{x, 78, w, 44};
  rrect(r.x, r.y, r.w, r.h, 12, active ? C::SURFACE2 : C::SURFACE);
  if (active) rrect_stroke(r.x, r.y, r.w, r.h, 12, 2, C::ACCENT);
  int tx = r.x + 12;
  if (ic) { ic(r.x + 20, r.y + 22, 17, C::ACCENT); tx = r.x + 34; }
  if (label) text(tx, r.y + 27, F_I14S, C::TEXT, label);
  ui::press_overlay(r, 12);
  return ui::clicked(r);
}

static int chip_width(bool icon, const char *label) {
  return (icon ? 34 : 12) + (label ? text_width(F_I14S, label) : 0) + 12;
}

static void stepper_pair(int x, const char *caps, const char *value, int *delta) {
  ui::label_caps(x, 394, caps);
  text(x, 434, F_G26, C::TEXT, value);
  *delta = 0;
  if (ui::step_button(Rect{x + 88, 392, 50, 52}, false)) *delta = -1;
  if (ui::step_button(Rect{x + 144, 392, 50, 52}, true)) *delta = 1;
}

void draw_editor(uint32_t) {
  Programme &p = g_ed.p;
  const Settings &s = g_settings;

  // Header
  if (ui::back_button(20, 18)) app_go(g_ed.live ? Screen::Walk : Screen::Programmes);
  ui::label_caps(78, 35, g_ed.live ? "EDIT REST OF WALK" : (g_ed.slot >= 0 ? "SAVED PROGRAMME" : "EDIT PROGRAMME"));
  text(78, 60, F_I20B, C::TEXT, p.name);
  if (!g_ed.live) {
    if (g_ed.slot >= 0 && ui::icon_button(Rect{232, 18, 48, 48}, 14, C::SURFACE, ui::icon::trash, C::DANGER)) {
      g_settings.saved_used[g_ed.slot] = 0;
      settings_save();
      app_toast("Programme deleted");
      app_go(Screen::Programmes);
      return;
    }
    if (ui::icon_button(Rect{288, 18, 48, 48}, 14, C::SURFACE, ui::icon::bookmark, C::ACCENT)) save_programme();
  }
  if (ui::fill_button(Rect{346, 18, 114, 48}, 14, C::GO, C::GO_INK, F_I16B, g_ed.live ? "Resume" : "Start", ui::icon::play)) {
    if (g_ed.live) {
      g_session.plan = p;
      g_session.tweaked = g_session.tweaked || p.edited;
      session_resume();
    } else {
      session_begin(p);
    }
    app_go(Screen::Walk);
    return;
  }

  // Chips (or the live-mode note)
  char dur[16], blk[20], rng[24];
  snprintf(dur, sizeof dur, "%d min", p.total_minutes());
  snprintf(blk, sizeof blk, "%d min blocks", p.block_min);
  if (p.pattern == PAT_STEADY) snprintf(rng, sizeof rng, "%s km/h", fmt_dk(p.hi));
  else snprintf(rng, sizeof rng, "%s–%s km/h", fmt_dk(p.lo), fmt_dk(p.hi));
  if (g_ed.live) {
    text(20, 106, F_I14M, C::MUTED, "Segments you've already walked are locked.");
  } else {
    int x = 20;
    int w1 = chip_width(true, dur), w2 = chip_width(true, blk), w3 = chip_width(false, rng);
    if (chip(x, w1, g_ed.panel == 1, ui::icon::clock, dur)) g_ed.panel = g_ed.panel == 1 ? 0 : 1;
    x += w1 + 8;
    if (chip(x, w2, g_ed.panel == 2, ui::icon::blocks, blk)) g_ed.panel = g_ed.panel == 2 ? 0 : 2;
    x += w2 + 8;
    if (chip(x, w3, g_ed.panel == 3, nullptr, rng)) g_ed.panel = g_ed.panel == 3 ? 0 : 3;
    x += w3 + 8;
    if (p.pattern == PAT_WANDER && x + 44 <= 460) {
      if (chip(x, 44, false, ui::icon::shuffle, nullptr)) {
        p.seed = (uint16_t)(p.seed * 31421u + 6927u + hal::millis());
        regenerate();
      }
    }
  }

  // Chart
  const int top = 134, bottom = 342;
  int scale_top = p.max_speed() > 60 ? p.max_speed() : 60;
  int gap = p.count > 24 ? 2 : (p.count > 14 ? 4 : 6);
  for (int i = 0; i < p.count; i++) {
    int bx, bw;
    profile_bar_span(p, 20, 440, gap, i, bx, bw);
    Rect hit{bx - gap / 2, top, bw + gap, bottom - top + 8};
    if (editable(i) && ui::clicked(hit)) {
      g_ed.sel = i;
      g_ed.panel = 0;
    }
  }
  ProfileStyle ps;
  ps.base_dk = 5; ps.top_dk = scale_top; ps.gap = gap; ps.radius = 6;
  ps.highlight = g_ed.sel; ps.labels = true; ps.past = g_ed.locked;
  draw_profile(p, 20, bottom, 440, 180, ps);
  int total = p.total_minutes();
  text(20, 360, F_I11S, C::MUTED2, "0");
  textf(460, 360, F_I11S, C::MUTED2, RIGHT, "%d min", total);
  textf(240, 361, F_I12M, C::TEXT2, CENTER, "≈ %.2f km in total", p.est_km());

  // Bottom panel
  rrect(20, 372, 440, 88, 18, C::SURFACE);
  if (g_ed.panel == 0) {
    int i = g_ed.sel;
    int t0 = p.start_minute(i);
    textf(36, 396, F_I11S, C::MUTED, LEFT, "SEGMENT %d OF %d · %d–%d MIN", i + 1, p.count, t0, t0 + p.mins[i]);
    int w = text(36, 438, F_G32, speed_color(p.speed[i]), fmt_dk(p.speed[i]));
    text(36 + w + 6, 438, F_I15M, C::MUTED, "km/h");
    bool can = editable(i);
    if (ui::step_button(Rect{264, 386, 60, 60}, false, C::SURFACE2, 16) && can && p.speed[i] > s.min_dk) {
      p.speed[i]--; p.edited = 1;
    }
    if (ui::step_button(Rect{332, 386, 60, 60}, true, C::SURFACE2, 16) && can && p.speed[i] < s.max_dk) {
      p.speed[i]++; p.edited = 1;
    }
    Rect more{400, 386, 48, 60};
    ui::icon::dots(424, 416, 22, C::MUTED);
    ui::press_overlay(more, 14);
    if (ui::clicked(more) && can) app_go(Screen::Segment);
  } else if (g_ed.panel == 1) {
    ui::label_caps(36, 396, "TOTAL TIME");
    textf(36, 438, F_G32, C::TEXT, LEFT, "%d min", p.total_min);
    int d = 0;
    if (ui::step_button(Rect{332, 386, 60, 60}, false, C::SURFACE2, 16)) d = -1;
    if (ui::step_button(Rect{400, 386, 48, 60}, true, C::SURFACE2, 16)) d = 1;
    if (d) {
      int t = p.total_min + d * p.block_min;
      int maxt = p.block_min * MAX_SEGS;
      if (t >= p.block_min && t <= maxt && t <= 240) { p.total_min = t; regenerate(); }
    }
  } else if (g_ed.panel == 2) {
    ui::label_caps(36, 396, "BLOCK LENGTH");
    textf(36, 438, F_G32, C::TEXT, LEFT, "%d min", p.block_min);
    int idx = 0;
    for (unsigned k = 0; k < sizeof BLOCKS; k++) if (BLOCKS[k] == p.block_min) idx = k;
    int d = 0;
    if (ui::step_button(Rect{332, 386, 60, 60}, false, C::SURFACE2, 16)) d = -1;
    if (ui::step_button(Rect{400, 386, 48, 60}, true, C::SURFACE2, 16)) d = 1;
    if (d) {
      int n = idx + d;
      if (n >= 0 && n < (int)sizeof BLOCKS) {
        p.block_min = BLOCKS[n];
        int segs = p.total_min / p.block_min;
        if (segs < 1) p.total_min = p.block_min;
        if (segs > MAX_SEGS) p.total_min = p.block_min * MAX_SEGS;
        p.total_min = p.total_min / p.block_min * p.block_min;
        regenerate();
      }
    }
  } else {
    int d;
    if (p.pattern == PAT_STEADY) {
      stepper_pair(36, "SPEED", fmt_dk(p.hi), &d);
      if (d) {
        int v = p.hi + d;
        if (v >= s.min_dk && v <= s.max_dk) { p.hi = p.lo = v; regenerate(); }
      }
    } else {
      stepper_pair(36, "LOWEST", fmt_dk(p.lo), &d);
      if (d) {
        int v = p.lo + d;
        if (v >= s.min_dk && v <= p.hi) { p.lo = v; regenerate(); }
      }
      stepper_pair(256, "HIGHEST", fmt_dk(p.hi), &d);
      if (d) {
        int v = p.hi + d;
        if (v <= s.max_dk && v >= p.lo) { p.hi = v; regenerate(); }
      }
    }
  }
}

// --- Segment sheet ---------------------------------------------------------------------

static void action_button(int x, const char *label, void (*ic)(float, float, float, Color), Color fg, Color line, bool *clicked) {
  Rect r{x, 399, 104, 56};
  rrect_stroke(r.x, r.y, r.w, r.h, 14, 2, line);
  ic(r.x + 52, r.y + 21, 18, fg);
  text(r.x + 52, r.y + 46, F_I12S, fg, label, CENTER);
  ui::press_overlay(r, 14);
  *clicked = ui::clicked(r);
}

void draw_segment(uint32_t) {
  Programme &p = g_ed.p;
  const Settings &s = g_settings;
  int i = g_ed.sel;

  ProfileStyle ps;
  ps.base_dk = 5; ps.top_dk = p.max_speed() > 60 ? p.max_speed() : 60;
  ps.gap = p.count > 24 ? 2 : 6; ps.radius = 6; ps.dim_except = i; ps.past = g_ed.locked;
  draw_profile(p, 20, 154, 440, 130, ps);

  rrect(0, 172, 480, 340, 24, C::SURFACE);
  rrect(218, 182, 44, 5, 3, C::GRABBER);
  Rect outside{0, 0, 480, 172};
  if (ui::clicked(outside)) { app_go(Screen::Editor); return; }

  if (ui::icon_button(Rect{20, 197, 48, 48}, 14, C::SURFACE2, ui::icon::back, C::TEXT) && editable(i - 1)) g_ed.sel = --i;
  if (ui::icon_button(Rect{412, 197, 48, 48}, 14, C::SURFACE2, ui::icon::forward, C::TEXT) && editable(i + 1)) g_ed.sel = ++i;
  textf(240, 218, F_I18B, C::TEXT, CENTER, "Segment %d of %d", i + 1, p.count);
  int t0 = p.start_minute(i);
  textf(240, 239, F_I13M, C::MUTED, CENTER, "%d:00 – %d:00", t0, t0 + p.mins[i]);

  // Speed row
  rrect(20, 255, 440, 60, 16, C::BG);
  text(36, 291, F_I14M, C::MUTED, "Speed");
  int w = text(110, 297, F_G28, speed_color(p.speed[i]), fmt_dk(p.speed[i]));
  text(110 + w + 6, 297, F_I14M, C::MUTED, "km/h");
  if (ui::step_button(Rect{348, 261, 52, 48}, false) && p.speed[i] > s.min_dk) { p.speed[i]--; p.edited = 1; }
  if (ui::step_button(Rect{406, 261, 52, 48}, true) && p.speed[i] < s.max_dk) { p.speed[i]++; p.edited = 1; }

  // Length row
  rrect(20, 325, 440, 60, 16, C::BG);
  text(36, 361, F_I14M, C::MUTED, "Length");
  w = textf(110, 367, F_G28, C::TEXT, LEFT, "%d", p.mins[i]);
  text(110 + w + 6, 367, F_I14M, C::MUTED, "min");
  if (ui::step_button(Rect{348, 331, 52, 48}, false) && p.mins[i] > 1) { p.mins[i]--; p.edited = 1; }
  if (ui::step_button(Rect{406, 331, 52, 48}, true) && p.mins[i] < 30 && p.total_minutes() < 240) { p.mins[i]++; p.edited = 1; }

  bool c_split, c_dup, c_del;
  action_button(20, "Split", ui::icon::split, C::TEXT2, C::LINE, &c_split);
  action_button(132, "Duplicate", ui::icon::copy, C::TEXT2, C::LINE, &c_dup);
  action_button(244, "Delete", ui::icon::trash, C::DANGER, C::DANGER_LINE, &c_del);
  if (ui::fill_button(Rect{356, 399, 104, 56}, 14, C::ACCENT, C::ACCENT_INK, F_I15S, "Done")) {
    app_go(Screen::Editor);
    return;
  }
  if (c_split && !seg_split(p, i)) app_toast("Segments under 2 min can't be split");
  if (c_dup && !seg_duplicate(p, i)) app_toast("That's the maximum number of segments");
  if (c_del) {
    if (p.count - g_ed.locked <= 1 || !seg_delete(p, i)) app_toast("A programme needs at least one segment");
    else if (g_ed.sel >= p.count) g_ed.sel = p.count - 1;
  }
}
