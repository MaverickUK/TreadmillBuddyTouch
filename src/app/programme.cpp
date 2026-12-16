#include "app/programme.h"

#include <string.h>

int Programme::total_minutes() const {
  int t = 0;
  for (int i = 0; i < count; i++) t += mins[i];
  return t;
}

int Programme::start_minute(int seg) const {
  int t = 0;
  for (int i = 0; i < seg && i < count; i++) t += mins[i];
  return t;
}

int Programme::segment_at(uint32_t elapsed_s) const {
  uint32_t t = 0;
  for (int i = 0; i < count; i++) {
    t += mins[i] * 60u;
    if (elapsed_s < t) return i;
  }
  return -1;
}

float Programme::est_km() const {
  float km = 0;
  for (int i = 0; i < count; i++) km += speed[i] * 0.1f * mins[i] / 60.0f;
  return km;
}

int Programme::min_speed() const {
  int m = 255;
  for (int i = 0; i < count; i++) if (speed[i] < m) m = speed[i];
  return count ? m : 0;
}

int Programme::max_speed() const {
  int m = 0;
  for (int i = 0; i < count; i++) if (speed[i] > m) m = speed[i];
  return m;
}

static const char *const NAMES[PAT_COUNT] = {"Wander", "Rolling Hills", "Pyramid", "Intervals", "Steady", "Ramp Up"};

const char *pattern_name(uint8_t p) { return p < PAT_COUNT ? NAMES[p] : "Custom"; }

const char *pattern_tag(uint8_t p) {
  switch (p) {
    case PAT_WANDER: return "CLASSIC";
    case PAT_INTERVALS: return "FAST / SLOW";
    default: return "";
  }
}

void pattern_defaults(uint8_t p, int &total, int &block, int &lo, int &hi) {
  switch (p) {
    case PAT_WANDER: total = 60; block = 5; lo = 20; hi = 35; break;
    case PAT_HILLS: total = 45; block = 5; lo = 20; hi = 35; break;
    case PAT_PYRAMID: total = 45; block = 5; lo = 20; hi = 40; break;
    case PAT_INTERVALS: total = 30; block = 2; lo = 25; hi = 40; break;
    case PAT_STEADY: total = 30; block = 5; lo = 30; hi = 30; break;
    case PAT_RAMP: default: total = 45; block = 5; lo = 20; hi = 40; break;
  }
}

static uint16_t rng(uint16_t &s) {  // xorshift16
  s ^= s << 7;
  s ^= s >> 9;
  s ^= s << 8;
  return s;
}

void generate(Programme &p) {
  int block = p.block_min < 1 ? 1 : p.block_min;
  int n = p.total_min / block;
  if (n < 1) n = 1;
  if (n > MAX_SEGS) n = MAX_SEGS;
  int lo = p.lo, hi = p.hi < p.lo ? p.lo : p.hi;
  const int step = 5;  // 0.5 km/h between neighbouring segments
  p.count = n;
  for (int i = 0; i < n; i++) p.mins[i] = block;

  switch (p.pattern) {
    case PAT_WANDER: {
      // Random walk in 0.5 km/h steps, bouncing off the limits (as the original)
      uint16_t s = p.seed ? p.seed : 0xACE1;
      int v = lo;
      for (int i = 0; i < n; i++) {
        p.speed[i] = v;
        int dir = (rng(s) & 1) ? 1 : -1;
        if (v + dir * step > hi) dir = -1;
        if (v + dir * step < lo) dir = 1;
        if (hi - lo < step) dir = 0;
        v += dir * step;
      }
      break;
    }
    case PAT_HILLS: {
      // Climb to the top, then roll between the top and a full step below
      int v = lo, dir = 1;
      int valley = hi - 2 * step < lo ? lo : hi - 2 * step;
      bool climbed = false;
      for (int i = 0; i < n; i++) {
        p.speed[i] = v;
        if (v >= hi) { dir = -1; climbed = true; }
        else if (climbed && v <= valley) dir = 1;
        v += dir * step;
        if (v > hi) v = hi;
        if (v < lo) v = lo;
      }
      break;
    }
    case PAT_PYRAMID:
      for (int i = 0; i < n; i++) {
        float t = n > 1 ? (float)i / (n - 1) : 0;
        float tri = 1.0f - (t * 2 - 1 < 0 ? 1 - t * 2 : t * 2 - 1);
        p.speed[i] = (uint8_t)(lo + (hi - lo) * tri + 0.5f);
      }
      break;
    case PAT_INTERVALS:
      for (int i = 0; i < n; i++) p.speed[i] = (i & 1) ? hi : lo;
      break;
    case PAT_STEADY:
      for (int i = 0; i < n; i++) p.speed[i] = hi;
      break;
    case PAT_RAMP:
    default:
      for (int i = 0; i < n; i++) {
        float t = n > 1 ? (float)i / (n - 1) : 0;
        p.speed[i] = (uint8_t)(lo + (hi - lo) * t + 0.5f);
      }
      break;
  }
  p.edited = 0;
}

void make_programme(Programme &p, uint8_t pattern) {
  memset(&p, 0, sizeof p);
  p.pattern = pattern;
  strncpy(p.name, pattern_name(pattern), sizeof p.name - 1);
  int total, block, lo, hi;
  pattern_defaults(pattern, total, block, lo, hi);
  p.total_min = total; p.block_min = block; p.lo = lo; p.hi = hi;
  p.seed = 0xACE1;
  generate(p);
}

bool seg_split(Programme &p, int i) {
  if (i < 0 || i >= p.count || p.count >= MAX_SEGS || p.mins[i] < 2) return false;
  memmove(&p.speed[i + 1], &p.speed[i], p.count - i);
  memmove(&p.mins[i + 1], &p.mins[i], p.count - i);
  int a = p.mins[i] / 2;
  p.mins[i + 1] = p.mins[i] - a;
  p.mins[i] = a;
  p.count++;
  p.edited = 1;
  return true;
}

bool seg_duplicate(Programme &p, int i) {
  if (i < 0 || i >= p.count || p.count >= MAX_SEGS) return false;
  memmove(&p.speed[i + 1], &p.speed[i], p.count - i);
  memmove(&p.mins[i + 1], &p.mins[i], p.count - i);
  p.count++;
  p.edited = 1;
  return true;
}

bool seg_delete(Programme &p, int i) {
  if (i < 0 || i >= p.count || p.count <= 1) return false;
  memmove(&p.speed[i], &p.speed[i + 1], p.count - i - 1);
  memmove(&p.mins[i], &p.mins[i + 1], p.count - i - 1);
  p.count--;
  p.edited = 1;
  return true;
}
