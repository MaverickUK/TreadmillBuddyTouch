#include <stdio.h>

#include "app/clock.h"
#include "app/screens.h"
#include "hal.h"

using namespace gfx;

namespace {
char bufs[6][24];
int next_buf = 0;
char *buf() {
  next_buf = (next_buf + 1) % 6;
  return bufs[next_buf];
}
}  // namespace

const char *fmt_dk(int dk) {
  char *b = buf();
  snprintf(b, 24, "%d.%d", dk / 10, dk % 10);
  return b;
}

const char *fmt_km(float m) {
  char *b = buf();
  int cm = (int)(m / 10.0f + 0.5f);  // hundredths of a km
  snprintf(b, 24, "%d.%02d", cm / 100, cm % 100);
  return b;
}

const char *fmt_mmss(int s) {
  char *b = buf();
  if (s < 0) s = 0;
  if (s >= 3600) snprintf(b, 24, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
  else snprintf(b, 24, "%d:%02d", s / 60, s % 60);
  return b;
}

const char *fmt_duration(uint32_t s) {
  char *b = buf();
  uint32_t m = (s + 30) / 60;
  if (m < 60) snprintf(b, 24, "%lu min", (unsigned long)m);
  else snprintf(b, 24, "%luh %02lum", (unsigned long)(m / 60), (unsigned long)(m % 60));
  return b;
}

int hour12(int hour) { return hour % 12 == 0 ? 12 : hour % 12; }
const char *ampm(int hour) { return hour < 12 ? "am" : "pm"; }

const char *fmt_hm(int hour, int minute) {
  char *b = buf();
  snprintf(b, 24, "%d:%02d%s", hour12(hour), minute, ampm(hour));
  return b;
}

int32_t today() {
  int64_t t = local_now();
  return (int32_t)(t / 86400);
}

void profile_bar_span(const Programme &p, int x, int w, int gap, int i, int &bx, int &bw) {
  int total = p.total_minutes();
  if (total <= 0) total = 1;
  float unit = (float)(w - gap * (p.count - 1)) / total;
  int start = p.start_minute(i);
  float x0 = x + start * unit + i * gap;
  float x1 = x0 + p.mins[i] * unit;
  bx = (int)(x0 + 0.5f);
  bw = (int)(x1 + 0.5f) - bx;
  if (bw < 1) bw = 1;
}

void draw_profile(const Programme &p, int x, int bottom, int w, int hmax, const ProfileStyle &s) {
  for (int i = 0; i < p.count; i++) {
    int bx, bw;
    profile_bar_span(p, x, w, s.gap, i, bx, bw);
    int dk = p.speed[i];
    int h = (dk - s.base_dk) * hmax / (s.top_dk - s.base_dk);
    if (h < 3) h = 3;
    if (h > hmax) h = hmax;
    Color c = speed_color(dk);
    uint8_t alpha = 255;
    if (i < s.past) c = C::PAST;
    if (s.future_faded && i > s.highlight && i != s.select) alpha = 140;
    if (s.dim_except >= 0 && i != s.dim_except) alpha = 90;
    int r = s.radius;
    if (r * 2 > bw) r = bw / 2;
    rrect(bx, bottom - h, bw, h, r, c, alpha);
    if (i == s.highlight || i == s.dim_except) {
      rrect_stroke(bx - 3, bottom - h - 3, bw + 6, h + 6, r + 3, s.labels ? 2.5f : 2.0f, C::WHITE);
    }
    if (i == s.select) {
      rrect_stroke(bx - 3, bottom - h - 3, bw + 6, h + 6, r + 3, 2.5f, C::ACCENT);
      text(bx + bw / 2, bottom - h - 9, F_G13, C::ACCENT, fmt_dk(dk), CENTER);
    }
    if (s.labels && bw >= 22) {
      bool sel = i == s.highlight;
      text(bx + bw / 2, bottom - h - 8, F_G13, sel ? C::WHITE : C::MUTED2, fmt_dk(dk), CENTER);
    }
  }
}

void header(const char *title, Screen back_to) {
  if (ui::back_button(20, 18)) app_go(back_to);
  text(78, 50, F_I22B, C::TEXT, title);
}
