// Walking: running view, speed-change countdown, paused, and the summary.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "app/dates.h"
#include "app/history.h"
#include "app/screens.h"
#include "app/session.h"
#include "app/store.h"
#include "app/treadmill.h"
#include "hal.h"

using namespace gfx;
using ui::Rect;

// A segment still to come, picked on the profile strip (or the NEXT card) so its
// speed can be changed while walking; -1 means the −/+ buttons nudge the current
// one. It lets go after a few seconds without a touch, or when the walk reaches it.
static int walk_sel = -1;
constexpr uint32_t SELECT_TIMEOUT_MS = 8000;

static void stat(int x, const char *caps, const char *value, const char *unit) {
  ui::label_caps(x, 296, caps);
  int w = text(x, 330, F_G26, C::TEXT, value);
  if (unit) text(x + w + 5, 330, F_I14M, C::MUTED, unit);
}

static void draw_countdown(uint32_t now) {
  Session &s = g_session;
  const Programme &p = s.plan;
  int next = s.countdown_next;
  int to = p.speed[next];
  int from = g_treadmill.target();
  bool up = to > from;
  Color c = speed_color(to);
  text(240, 40, F_I15S, c, up ? "SPEEDING UP" : "SLOWING DOWN", CENTER);

  int left = s.countdown_s();
  float frac = g_settings.countdown_s ? (float)left / g_settings.countdown_s : 0;
  if (frac > 1) frac = 1;
  arc(240, 142, 88, 10, 0, 360, C::SURFACE2);
  arc(240, 142, 88, 10, 0, 360 * frac, c);
  if (up) ui::icon::arrow_up(240, 124, 76, c);
  else ui::icon::arrow_down(240, 124, 76, c);
  textf(240, 196, F_G32, C::TEXT, CENTER, "%d", left);

  const char *v = fmt_dk(to);
  int vw = text_width(F_G64, v), uw = text_width(F_I18M, "km/h");
  int x = 240 - (vw + 10 + uw) / 2;
  text(x, 306, F_G64, c, v);
  text(x + vw + 10, 306, F_I18M, C::MUTED, "km/h");
  int taps = (up ? to - from : from - to) / (g_settings.tap_dk ? g_settings.tap_dk : 1);
  textf(240, 338, F_I15M, C::TEXT2, CENTER, "from %s · %d tap%s on the remote", fmt_dk(from), taps, taps == 1 ? "" : "s");

  char keep[24];
  snprintf(keep, sizeof keep, "Stay at %s", fmt_dk(from));
  if (ui::outline_button(Rect{20, 396, 215, 64}, 18, C::LINE, C::TEXT, F_I16S, keep)) session_keep_speed();
  if (ui::fill_button(Rect{245, 396, 215, 64}, 18, C::SURFACE, C::TEXT, F_I16S, "Change now")) session_change_now();
}

static void draw_paused(uint32_t now) {
  Session &s = g_session;
  walk_sel = -1;
  int pw = text_width(F_I14S, "PAUSED") + 44;
  rrect(20, 20, pw, 34, 17, C::WARN_BG);
  ui::icon::pause(38, 37, 14, C::WARN);
  text(52, 42, F_I14S, C::WARN, "PAUSED");
  int ps = (int)((now - s.paused_at) / 1000);
  int w = text(460, 42, F_G16, C::TEXT, fmt_mmss(ps), RIGHT);
  text(460 - w - 6, 42, F_I14M, C::MUTED, "for", RIGHT);

  text(20, 150, F_G84, C::TEXT, fmt_mmss(s.elapsed_ms / 1000));
  textf(20, 182, F_I15M, C::TEXT2, LEFT, "of %s · %s km est. · %s", fmt_mmss(s.plan.total_minutes() * 60), fmt_km(s.dist_m), s.plan.name);

  rrect(20, 200, 440, 72, 16, C::SURFACE);
  ui::icon::info(44, 224, 22, C::ACCENT);
  int seg = s.plan.segment_at(s.elapsed_ms / 1000);
  if (seg < 0) seg = s.plan.count - 1;
  text(66, 229, F_I14M, C::TEXT2, "Belt is stopped. Resume restarts it, then steps");
  textf(66, 250, F_I14M, C::TEXT2, LEFT, "back up to %s km/h before the clock carries on.", fmt_dk(s.plan.speed[seg]));

  if (ui::fill_button(Rect{20, 312, 440, 74}, 18, C::GO, C::GO_INK, F_I20B, "Resume", ui::icon::play)) session_resume();
  if (ui::outline_button(Rect{20, 396, 215, 64}, 16, C::LINE, C::TEXT, F_I16S, "End & save")) {
    session_end();
    app_go(Screen::Complete);
  }
  if (ui::outline_button(Rect{245, 396, 215, 64}, 16, C::LINE, C::TEXT, F_I16S, "Edit rest of plan")) {
    if (s.plan.segment_at(s.elapsed_ms / 1000) >= 0 && s.seg + 1 < s.plan.count) {
      editor_open(s.plan, -1, true);
      app_go(Screen::Editor);
    } else {
      app_toast("You're on the last segment");
    }
  }
}

void draw_walk(uint32_t now) {
  Session &s = g_session;
  if (s.state == SessionState::None) { app_go(Screen::Home); return; }
  if (s.state == SessionState::Done) { app_go(Screen::Complete); return; }
  if (s.state == SessionState::Paused) { draw_paused(now); return; }
  if (s.countdown) { draw_countdown(now); return; }

  const Programme &p = s.plan;
  const bool starting = s.state == SessionState::Starting;
  int seg = s.seg;
  if (starting || walk_sel <= seg || walk_sel >= p.count || ui::idle_ms() > SELECT_TIMEOUT_MS) walk_sel = -1;
  const int sel = walk_sel;

  text(20, 36, F_I14S, C::TEXT, p.name);
  if (sel >= 0) {
    textf(460, 36, F_I14S, C::ACCENT, RIGHT, "Changing segment %d of %d", sel + 1, p.count);
  } else if (g_treadmill.adjusting() && !starting) {
    textf(460, 36, F_I14M, C::ACCENT, RIGHT, "Adjusting to %s…", fmt_dk(g_treadmill.target()));
  } else {
    textf(460, 36, F_I14M, C::MUTED, RIGHT, "Segment %d of %d", seg + 1, p.count);
  }

  if (starting) {
    int ms = g_treadmill.start_remaining_ms(now);
    textf(20, 150, F_G120, C::ACCENT, LEFT, "%d", (ms + 999) / 1000);
    text(130, 104, F_I22B, C::TEXT, s.resuming ? "Resuming…" : "Starting belt…");
    text(130, 132, F_I14M, C::MUTED, "Step on once the belt is moving.");
    textf(130, 154, F_I14M, C::MUTED, LEFT, "Then it ramps to %s km/h.", fmt_dk(p.speed[seg]));
  } else {
    int dk = g_treadmill.speed();
    int w = text(18, 160, F_G120, speed_color(dk), fmt_dk(dk));
    text(18 + w + 8, 160, F_I18M, C::MUTED, "km/h");

    // Next change card. Tap it to change the next segment's speed; while a segment
    // is picked it shows that one instead, and a tap hands −/+ back to now.
    Rect card{310, 62, 150, 112};
    rrect(card.x, card.y, card.w, card.h, 16, C::SURFACE);
    ui::press_overlay(card, 16);
    if (ui::clicked(card)) walk_sel = sel >= 0 ? -1 : (seg + 1 < p.count ? seg + 1 : -1);
    int left = s.countdown_s();
    if (sel >= 0) {
      rrect_stroke(card.x, card.y, card.w, card.h, 16, 2, C::ACCENT);
      char caps[16];
      snprintf(caps, sizeof caps, "SEGMENT %d", sel + 1);
      ui::label_caps(324, 86, caps, C::ACCENT);
      int sw = text(324, 118, F_G24, speed_color(p.speed[sel]), fmt_dk(p.speed[sel]));
      text(324 + sw + 5, 118, F_I12M, C::MUTED, "km/h");
      int w2 = text(324, 144, F_I14M, C::TEXT2, "starts in ");
      text(324 + w2, 144, F_G16, C::TEXT, fmt_mmss(p.start_minute(sel) * 60 - (int)(s.elapsed_ms / 1000)));
      text(324, 164, F_I12M, C::MUTED, "Tap here when done");
    } else if (seg + 1 < p.count) {
      int nd = p.speed[seg + 1];
      ui::label_caps(324, 86, "NEXT");
      Color c = nd == g_treadmill.target() ? C::TEXT : speed_color(nd);
      if (nd > g_treadmill.target()) ui::icon::arrow_up(334, 109, 20, c);
      else if (nd < g_treadmill.target()) ui::icon::arrow_down(334, 109, 20, c);
      else ui::icon::minus(334, 109, 20, c);
      text(350, 118, F_G24, c, fmt_dk(nd));
    } else {
      ui::label_caps(324, 86, "FINISH");
      ui::icon::check(334, 109, 20, C::GO);
      text(350, 118, F_G24, C::GO, "Done");
    }
    if (sel < 0) {
      int w2 = text(324, 144, F_I14M, C::TEXT2, "in ");
      text(324 + w2, 144, F_G16, C::TEXT, fmt_mmss(left < 0 ? s.remaining_s() : left));
      int seg_len = p.mins[seg] * 60;
      float frac = seg_len ? 1.0f - (float)(left < 0 ? s.remaining_s() : left) / seg_len : 0;
      if (frac < 0) frac = 0;
      if (frac > 1) frac = 1;
      rrect(324, 156, 122, 4, 2, C::SURFACE2);
      if (frac > 0) rrect(324, 156, (int)(122 * frac) < 4 ? 4 : (int)(122 * frac), 4, 2, C::MUTED);
    }
  }

  // Profile strip with position marker
  ProfileStyle ps;
  ps.base_dk = 5; ps.top_dk = p.max_speed() > 40 ? p.max_speed() : 40;
  ps.gap = p.count > 24 ? 2 : 4; ps.radius = 4;
  ps.past = seg; ps.highlight = seg; ps.future_faded = true; ps.select = sel;
  draw_profile(p, 20, 266, 440, 72, ps);
  // Tap a bar still to come to pick it; tap the current one to let go.
  for (int i = seg; i < p.count && !starting; i++) {
    int bx, bw;
    profile_bar_span(p, 20, 440, ps.gap, i, bx, bw);
    if (ui::clicked(Rect{bx - ps.gap / 2, 180, bw + ps.gap, 96})) walk_sel = i > seg ? i : -1;
  }
  int total_s = p.total_minutes() * 60;
  float pos = total_s ? (float)(s.elapsed_ms / 1000) / total_s : 0;
  capsule(20 + 440 * pos, 188, 20 + 440 * pos, 270, 1.5f, C::WHITE);

  stat(20, "ELAPSED", fmt_mmss(s.elapsed_ms / 1000), nullptr);
  stat(169, "REMAINING", fmt_mmss(s.remaining_s()), nullptr);
  stat(318, "DISTANCE · EST", fmt_km(s.dist_m), "km");

  // Controls: −/+ nudge the belt, or change the picked segment's plan
  const bool can_step = !starting;
  Color nudge_fg = can_step ? (sel >= 0 ? C::ACCENT : C::TEXT) : C::DIM;
  Rect dn{20, 352, 96, 108}, up{364, 352, 96, 108};
  rrect(dn.x, dn.y, dn.w, dn.h, 18, C::SURFACE);
  rrect(up.x, up.y, up.w, up.h, 18, C::SURFACE);
  ui::icon::minus(68, 396, 28, nudge_fg);
  ui::icon::plus(412, 396, 28, nudge_fg);
  const char *tap = fmt_dk(g_settings.tap_dk);
  text(68, 432, F_I12M, C::MUTED, tap, CENTER);
  text(412, 432, F_I12M, C::MUTED, tap, CENTER);
  if (sel >= 0) {
    rrect_stroke(dn.x, dn.y, dn.w, dn.h, 18, 2, C::ACCENT);
    rrect_stroke(up.x, up.y, up.w, up.h, 18, 2, C::ACCENT);
  }
  if (can_step) {
    ui::press_overlay(dn, 18);
    ui::press_overlay(up, 18);
    int d = 0;
    if (ui::repeat(dn)) d = -g_settings.tap_dk;
    if (ui::repeat(up)) d = g_settings.tap_dk;
    if (d && sel >= 0) session_set_segment_speed(sel, p.speed[sel] + d);
    else if (d) session_nudge(d);
  }
  if (ui::fill_button(Rect{126, 352, 228, 108}, 18, C::TEXT, C::BG, F_I20B, starting ? "Stop" : "Pause",
                      starting ? ui::icon::stop : ui::icon::pause)) {
    session_pause();
  }
}

void draw_complete(uint32_t) {
  Session &s = g_session;
  walk_sel = -1;
  const SessionRecord &r = s.result;

  circle(46, 46, 26, C::GO);
  ui::icon::check(46, 46, 28, C::GO_INK);
  text(86, 44, F_I26B, C::TEXT, "Session complete");
  DateTime a = split_time(r.start), b = split_time((int64_t)r.start + r.dur_s);
  textf(86, 67, F_I14M, C::MUTED, LEFT, "%s · %s – %s · %s", s.plan.name, fmt_hm(a.hour, a.minute), fmt_hm(b.hour, b.minute),
        s.logged ? "saved" : "not saved");

  struct Cell { const char *caps, *value, *unit; };
  char kcal[12];
  snprintf(kcal, sizeof kcal, "≈%u", r.kcal);
  Cell cells[4] = {
      {"TIME", fmt_mmss(r.dur_s), nullptr},
      {"DISTANCE · EST", fmt_km(r.dist_m), "km"},
      {"AVG SPEED", fmt_dk(r.avg_dk), "km/h"},
      {"ENERGY · EST", kcal, "kcal"},
  };
  for (int i = 0; i < 4; i++) {
    int x = 20 + (i % 2) * 225, y = 90 + (i / 2) * 88;
    rrect(x, y, 215, 78, 16, C::SURFACE);
    ui::label_caps(x + 16, y + 26, cells[i].caps);
    int w = text(x + 16, y + 64, F_G34, C::TEXT, cells[i].value);
    if (cells[i].unit) text(x + 16 + w + 6, y + 64, F_I15M, C::MUTED, cells[i].unit);
  }

  int32_t day = (int32_t)(r.start / 86400);
  DayTotal dt = history_day(day);
  bool reached = dt.dist_m >= g_settings.goal_m;
  rrect(20, 268, 440, 66, 16, reached ? C::GOAL_BG : C::SURFACE);
  text(36, 294, F_I14S, reached ? C::GOAL_TEXT : C::TEXT, reached ? "Daily goal reached" : "Daily goal");
  textf(444, 294, F_I14M, C::TEXT2, RIGHT, "%s / %s km · %d-day streak", fmt_km(dt.dist_m), fmt_km(g_settings.goal_m),
        history_streak(day));
  float frac = g_settings.goal_m ? (float)dt.dist_m / g_settings.goal_m : 1;
  if (frac > 1) frac = 1;
  rrect(36, 308, 408, 8, 4, C::SURFACE2);
  if (frac > 0) rrect(36, 308, (int)(408 * frac) < 8 ? 8 : (int)(408 * frac), 8, 4, reached ? C::GO : C::ACCENT);

  if (!s.logged) text(20, 366, F_I13M, C::MUTED, "Under 30 seconds - not added to your history.");
  else if (r.flags & 1) text(20, 366, F_I13M, C::MUTED, "Finished the full programme.");
  else text(20, 366, F_I13M, C::MUTED, "Ended early - the time you walked is saved.");

  if (ui::outline_button(Rect{20, 392, 215, 68}, 16, C::LINE, C::TEXT, F_I15S,
                         s.tweaked ? "Save tweaks as new" : "Save as programme")) {
    editor_open(s.plan, -1, false);
    app_go(Screen::Editor);
  }
  if (ui::fill_button(Rect{245, 392, 215, 68}, 16, C::GO, C::GO_INK, F_I20B, "Done")) {
    s.state = SessionState::None;
    app_go(Screen::Home);
  }
}
