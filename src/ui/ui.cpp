#include "ui/ui.h"

#include <math.h>
#include <string.h>

using namespace gfx;

namespace ui {

namespace {
bool down = false, was_down = false, released = false, consumed = false;
bool press_noted = false;   // this touch has landed on a control
bool press_sound = false;   // waiting for ui::take_press_sound()
int cur_x = -1, cur_y = -1, start_x = -1, start_y = -1;
uint32_t now = 0, down_since = 0, last_repeat = 0, last_touch = 0;
}  // namespace

void input(bool d, int x, int y, uint32_t now_ms) {
  now = now_ms;
  was_down = down;
  released = was_down && !d;
  if (d) {
    if (!was_down) {
      start_x = x; start_y = y;
      down_since = now_ms;
      last_repeat = 0;
      press_noted = false;
    }
    cur_x = x; cur_y = y;
    last_touch = now_ms;
  }
  if (!d && !released) consumed = false;
  down = d;
}

bool touching() { return down; }
void consume() { consumed = true; }
uint32_t idle_ms() { return now - last_touch; }

bool take_press_sound() {
  bool s = press_sound;
  press_sound = false;
  return s;
}

bool clicked(const Rect &r) {
  // Every control asks clicked() each frame, so the first frame a finger is down
  // on one is the moment to give audible feedback.
  if (down && !consumed && !press_noted && r.contains(start_x, start_y)) {
    press_noted = true;
    press_sound = true;
  }
  if (!released || consumed) return false;
  if (r.contains(start_x, start_y) && r.contains(cur_x, cur_y)) {
    consumed = true;  // one click per release
    return true;
  }
  return false;
}

bool held(const Rect &r) {
  return down && !consumed && r.contains(start_x, start_y) && r.contains(cur_x, cur_y);
}

bool repeat(const Rect &r) {
  if (clicked(r)) return last_repeat == 0;  // first tap, unless repeats already fired
  if (!held(r)) return false;
  uint32_t t = now - down_since;
  if (t < 450) return false;
  if (last_repeat == 0 || now - last_repeat >= 110) {
    last_repeat = now;
    press_sound = true;
    return true;
  }
  return false;
}

// --- widgets ---------------------------------------------------------------------

void press_overlay(const Rect &r, int radius) {
  if (held(r)) rrect(r.x, r.y, r.w, r.h, radius, C::WHITE, 28);
}

bool back_button(int x, int y) {
  Rect r{x, y, 48, 48};
  return icon_button(r, 14, C::SURFACE, icon::back, C::TEXT);
}

bool icon_button(const Rect &r, int radius, Color bg, void (*ic)(float, float, float, Color), Color fg) {
  rrect(r.x, r.y, r.w, r.h, radius, bg);
  if (ic) ic(r.x + r.w * 0.5f, r.y + r.h * 0.5f, 22, fg);
  press_overlay(r, radius);
  return clicked(r);
}

bool fill_button(const Rect &r, int radius, Color bg, Color fg, FontId f, const char *label,
                 void (*ic)(float, float, float, Color)) {
  rrect(r.x, r.y, r.w, r.h, radius, bg);
  const Font &ft = g_fonts[f];
  int tw = text_width(f, label);
  int iw = ic ? 26 : 0;
  int x = r.x + (r.w - tw - iw) / 2;
  int base = r.y + (r.h + ft.cap) / 2;
  if (ic) ic(x + 9, r.y + r.h * 0.5f, 18, fg);
  text(x + iw, base, f, fg, label);
  press_overlay(r, radius);
  return clicked(r);
}

bool outline_button(const Rect &r, int radius, Color line, Color fg, FontId f, const char *label) {
  rrect_stroke(r.x, r.y, r.w, r.h, radius, 2, line);
  const Font &ft = g_fonts[f];
  text(r.x + r.w / 2, r.y + (r.h + ft.cap) / 2, f, fg, label, CENTER);
  press_overlay(r, radius);
  return clicked(r);
}

bool step_button(const Rect &r, bool plus, Color bg, int radius) {
  rrect(r.x, r.y, r.w, r.h, radius, bg);
  float cx = r.x + r.w * 0.5f, cy = r.y + r.h * 0.5f;
  if (plus) icon::plus(cx, cy, 24, C::TEXT); else icon::minus(cx, cy, 24, C::TEXT);
  press_overlay(r, radius);
  return repeat(r);
}

int segmented(const Rect &r, const char *const *labels, int count, int selected) {
  rrect(r.x, r.y, r.w, r.h, 14, C::SURFACE);
  int result = -1;
  int inner = r.w - 8 - (count - 1) * 2;
  int x = r.x + 4;
  for (int i = 0; i < count; i++) {
    int w = inner / count + (i < inner % count ? 1 : 0);
    Rect b{x, r.y + 4, w, r.h - 8};
    bool sel = i == selected;
    if (sel) rrect(b.x, b.y, b.w, b.h, 10, C::ACCENT);
    text(b.x + b.w / 2, b.y + (b.h + g_fonts[F_I14S].cap) / 2, F_I14S, sel ? C::ACCENT_INK : C::TEXT2, labels[i], CENTER);
    if (!sel) press_overlay(b, 10);
    if (clicked(b)) result = i;
    x += w + 2;
  }
  return result;
}

void label_caps(int x, int baseline, const char *s, Color c, Align a) {
  text(x, baseline, F_I11S, c, s, a);
}

// --- icons --------------------------------------------------------------------------

namespace icon {

static inline void line(float x1, float y1, float x2, float y2, float w, Color c) { capsule(x1, y1, x2, y2, w * 0.5f, c); }

void back(float cx, float cy, float s, Color c) {
  float k = s / 24;
  line(cx + 3 * k, cy - 6 * k, cx - 3 * k, cy, 2.4f * k, c);
  line(cx - 3 * k, cy, cx + 3 * k, cy + 6 * k, 2.4f * k, c);
}
void forward(float cx, float cy, float s, Color c) {
  float k = s / 24;
  line(cx - 3 * k, cy - 6 * k, cx + 3 * k, cy, 2.4f * k, c);
  line(cx + 3 * k, cy, cx - 3 * k, cy + 6 * k, 2.4f * k, c);
}
void play(float cx, float cy, float s, Color c) {
  float k = s / 24;
  triangle(cx - 5 * k, cy - 7.5f * k, cx - 5 * k, cy + 7.5f * k, cx + 8 * k, cy, c);
}
void pause(float cx, float cy, float s, Color c) {
  float k = s / 24;
  rrect((int)(cx - 6 * k), (int)(cy - 7.5f * k), (int)(4 * k + 0.5f), (int)(15 * k), (int)(k), c);
  rrect((int)(cx + 2 * k), (int)(cy - 7.5f * k), (int)(4 * k + 0.5f), (int)(15 * k), (int)(k), c);
}
void stop(float cx, float cy, float s, Color c) {
  float k = s / 24;
  rrect((int)(cx - 6 * k), (int)(cy - 6 * k), (int)(12 * k), (int)(12 * k), (int)(2 * k), c);
}
void plus(float cx, float cy, float s, Color c) {
  float k = s / 24;
  line(cx, cy - 7 * k, cx, cy + 7 * k, 2.6f * k, c);
  line(cx - 7 * k, cy, cx + 7 * k, cy, 2.6f * k, c);
}
void minus(float cx, float cy, float s, Color c) {
  float k = s / 24;
  line(cx - 7 * k, cy, cx + 7 * k, cy, 2.6f * k, c);
}
void check(float cx, float cy, float s, Color c) {
  float k = s / 24;
  line(cx - 7 * k, cy + 0.5f * k, cx - 2.5f * k, cy + 5 * k, 3 * k, c);
  line(cx - 2.5f * k, cy + 5 * k, cx + 7 * k, cy - 4.5f * k, 3 * k, c);
}
void arrow_up(float cx, float cy, float s, Color c) {
  float k = s / 24;
  line(cx, cy + 8 * k, cx, cy - 8 * k, 2.8f * k, c);
  line(cx - 7 * k, cy - 1 * k, cx, cy - 8 * k, 2.8f * k, c);
  line(cx + 7 * k, cy - 1 * k, cx, cy - 8 * k, 2.8f * k, c);
}
void arrow_down(float cx, float cy, float s, Color c) {
  float k = s / 24;
  line(cx, cy - 8 * k, cx, cy + 8 * k, 2.8f * k, c);
  line(cx - 7 * k, cy + 1 * k, cx, cy + 8 * k, 2.8f * k, c);
  line(cx + 7 * k, cy + 1 * k, cx, cy + 8 * k, 2.8f * k, c);
}
void clock(float cx, float cy, float s, Color c) {
  float k = s / 24;
  arc(cx, cy, 8.5f * k, 2.2f * k, 0, 360, c);
  line(cx, cy - 4.5f * k, cx, cy, 2.2f * k, c);
  line(cx, cy, cx + 3 * k, cy + 2 * k, 2.2f * k, c);
}
void bars(float cx, float cy, float s, Color c) {
  float k = s / 24;
  line(cx - 7 * k, cy + 8 * k, cx - 7 * k, cy + 2 * k, 2.2f * k, c);
  line(cx - 2.3f * k, cy + 8 * k, cx - 2.3f * k, cy - 3 * k, 2.2f * k, c);
  line(cx + 2.3f * k, cy + 8 * k, cx + 2.3f * k, cy, 2.2f * k, c);
  line(cx + 7 * k, cy + 8 * k, cx + 7 * k, cy - 7 * k, 2.2f * k, c);
}
void blocks(float cx, float cy, float s, Color c) {
  float k = s / 24;
  line(cx - 8 * k, cy + 8 * k, cx + 8 * k, cy + 8 * k, 2 * k, c);
  line(cx - 5 * k, cy + 8 * k, cx - 5 * k, cy - 1 * k, 2 * k, c);
  line(cx, cy + 8 * k, cx, cy - 7 * k, 2 * k, c);
  line(cx + 5 * k, cy + 8 * k, cx + 5 * k, cy + 1 * k, 2 * k, c);
}
void calendar(float cx, float cy, float s, Color c) {
  float k = s / 24;
  rrect_stroke((int)(cx - 9 * k), (int)(cy - 7 * k), (int)(18 * k), (int)(17 * k), (int)(3 * k), 2 * k, c);
  line(cx - 9 * k, cy - 2 * k, cx + 9 * k, cy - 2 * k, 2 * k, c);
  line(cx - 4 * k, cy - 10 * k, cx - 4 * k, cy - 6 * k, 2 * k, c);
  line(cx + 4 * k, cy - 10 * k, cx + 4 * k, cy - 6 * k, 2 * k, c);
}
void gear(float cx, float cy, float s, Color c) {
  float k = s / 24;
  for (int i = 0; i < 8; i++) {
    float a = i * 0.785398f;
    float sx = sinf(a), cyy = cosf(a);
    line(cx + sx * 7 * k, cy - cyy * 7 * k, cx + sx * 9.5f * k, cy - cyy * 9.5f * k, 3 * k, c);
  }
  arc(cx, cy, 6.5f * k, 2.4f * k, 0, 360, c);
  arc(cx, cy, 2.6f * k, 2 * k, 0, 360, c);
}
void dots(float cx, float cy, float s, Color c) {
  float k = s / 24;
  circle(cx, cy - 7 * k, 2 * k, c);
  circle(cx, cy, 2 * k, c);
  circle(cx, cy + 7 * k, 2 * k, c);
}
void split(float cx, float cy, float s, Color c) {
  float k = s / 24;
  line(cx, cy - 9 * k, cx, cy + 9 * k, 2.2f * k, c);
  line(cx - 6 * k, cy - 4 * k, cx - 9 * k, cy, 2.2f * k, c);
  line(cx - 9 * k, cy, cx - 6 * k, cy + 4 * k, 2.2f * k, c);
  line(cx + 6 * k, cy - 4 * k, cx + 9 * k, cy, 2.2f * k, c);
  line(cx + 9 * k, cy, cx + 6 * k, cy + 4 * k, 2.2f * k, c);
}
void copy(float cx, float cy, float s, Color c) {
  float k = s / 24;
  rrect_stroke((int)(cx - 4 * k), (int)(cy - 4 * k), (int)(13 * k), (int)(13 * k), (int)(2 * k), 2.2f * k, c);
  line(cx - 9 * k, cy + 4 * k, cx - 9 * k, cy - 9 * k, 2.2f * k, c);
  line(cx - 9 * k, cy - 9 * k, cx + 4 * k, cy - 9 * k, 2.2f * k, c);
}
void trash(float cx, float cy, float s, Color c) {
  float k = s / 24;
  line(cx - 8 * k, cy - 5 * k, cx + 8 * k, cy - 5 * k, 2.2f * k, c);
  line(cx - 3 * k, cy - 8 * k, cx + 3 * k, cy - 8 * k, 2.2f * k, c);
  line(cx - 6 * k, cy - 5 * k, cx - 5 * k, cy + 8 * k, 2.2f * k, c);
  line(cx + 6 * k, cy - 5 * k, cx + 5 * k, cy + 8 * k, 2.2f * k, c);
  line(cx - 5 * k, cy + 8 * k, cx + 5 * k, cy + 8 * k, 2.2f * k, c);
}
void info(float cx, float cy, float s, Color c) {
  float k = s / 24;
  arc(cx, cy, 9 * k, 2.2f * k, 0, 360, c);
  line(cx, cy - 1 * k, cx, cy + 5 * k, 2.2f * k, c);
  circle(cx, cy - 4.5f * k, 1.3f * k, c);
}
void flame(float cx, float cy, float s, Color c) {
  float k = s / 24;
  circle(cx, cy + 3 * k, 5 * k, c);
  triangle(cx - 4.6f * k, cy + 1.5f * k, cx + 4.6f * k, cy + 1.5f * k, cx + 1 * k, cy - 9 * k, c);
}
void shuffle(float cx, float cy, float s, Color c) {
  float k = s / 24;
  arc(cx, cy, 7 * k, 2.2f * k, 40, 280, c);
  triangle(cx + 4 * k, cy - 9.5f * k, cx + 9.5f * k, cy - 7.5f * k, cx + 5 * k, cy - 3 * k, c);
}
void bookmark(float cx, float cy, float s, Color c) {
  float k = s / 24;
  line(cx - 6 * k, cy - 8 * k, cx + 6 * k, cy - 8 * k, 2.2f * k, c);
  line(cx - 6 * k, cy - 8 * k, cx - 6 * k, cy + 9 * k, 2.2f * k, c);
  line(cx + 6 * k, cy - 8 * k, cx + 6 * k, cy + 9 * k, 2.2f * k, c);
  line(cx - 6 * k, cy + 9 * k, cx, cy + 4 * k, 2.2f * k, c);
  line(cx + 6 * k, cy + 9 * k, cx, cy + 4 * k, 2.2f * k, c);
}

}  // namespace icon
}  // namespace ui
