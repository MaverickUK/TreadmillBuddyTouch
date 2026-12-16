#include "gfx/canvas.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "hal.h"

namespace gfx {

namespace {

enum OpType : uint8_t { OP_RECT, OP_RRECT, OP_RSTROKE, OP_CAPSULE, OP_CIRCLE, OP_ARC, OP_TRI, OP_TEXT };

struct Op {
  uint8_t type;
  uint8_t aux;      // alpha, or font id for text
  Color color;
  int16_t x0, y0, x1, y1;  // clipped bounding box, x1/y1 exclusive
  union {
    struct { int16_t x, y, w, h, r; float t; } box;
    float f[6];
    struct { int16_t x, y; uint16_t off, len; } txt;
  };
};

constexpr int MAX_OPS = 240;   // busiest screen (month calendar) uses ~110
constexpr int TEXT_ARENA = 1536;  // busiest screen uses ~240 bytes
constexpr int STRIP_H = 8;

Op ops[MAX_OPS];
int op_count = 0;
char text_arena[TEXT_ARENA];
int text_used = 0;
Color bg_color = 0;
uint32_t last_hash = 0;
Color strip[W * STRIP_H];
Stats st;

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline int mini(int a, int b) { return a < b ? a : b; }
inline int maxi(int a, int b) { return a > b ? a : b; }

inline Color blend(Color d, Color s, uint32_t a) {  // a: 0..255
  uint32_t a5 = (a * 32 + 128) >> 8;
  if (a5 == 0) return d;
  if (a5 >= 32) return s;
  uint32_t fg = (s | ((uint32_t)s << 16)) & 0x07E0F81Fu;
  uint32_t bgc = (d | ((uint32_t)d << 16)) & 0x07E0F81Fu;
  uint32_t r = ((fg * a5 + bgc * (32 - a5)) >> 5) & 0x07E0F81Fu;
  return (Color)(r | (r >> 16));
}

inline uint32_t cov_alpha(float d, uint8_t alpha = 255) {  // d: signed distance, negative inside
  float c = clampf(0.5f - d, 0.0f, 1.0f);
  return (uint32_t)(c * alpha + 0.5f);
}

Op *push(uint8_t type, int x0, int y0, int x1, int y1) {
  x0 = maxi(x0, 0); y0 = maxi(y0, 0); x1 = mini(x1, W); y1 = mini(y1, H);
  if (x0 >= x1 || y0 >= y1) return nullptr;
  if (op_count >= MAX_OPS) { st.overflow = true; return nullptr; }
  Op *o = &ops[op_count++];
  memset(o, 0, sizeof(*o));
  o->type = type;
  o->x0 = x0; o->y0 = y0; o->x1 = x1; o->y1 = y1;
  return o;
}

float sd_rbox(float px, float py, float cx, float cy, float hw, float hh, float r) {
  float qx = fabsf(px - cx) - (hw - r);
  float qy = fabsf(py - cy) - (hh - r);
  float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
  float inside = qx > qy ? qx : qy;
  if (inside > 0) inside = 0;
  return sqrtf(ox * ox + oy * oy) + inside - r;
}

// --- rasterisers (each draws op o into strip rows [sy0, sy1)) ------------------

void r_rect(const Op &o, int sy0, int sy1) {
  int ya = maxi(o.y0, sy0), yb = mini(o.y1, sy1);
  for (int y = ya; y < yb; y++) {
    Color *row = strip + (y - sy0) * W;
    if (o.aux == 255) {
      for (int x = o.x0; x < o.x1; x++) row[x] = o.color;
    } else {
      for (int x = o.x0; x < o.x1; x++) row[x] = blend(row[x], o.color, o.aux);
    }
  }
}

void r_rrect(const Op &o, int sy0, int sy1, bool stroke) {
  const float bx = o.box.x, by = o.box.y, bw = o.box.w, bh = o.box.h;
  const float r = o.box.r, t = o.box.t;
  const float cx = bx + bw * 0.5f, cy = by + bh * 0.5f, hw = bw * 0.5f, hh = bh * 0.5f;
  const int band = (int)ceilf(stroke ? (r > t ? r : t) : r) + 1;
  const int edge = stroke ? (int)ceilf(t) + 1 : 0;
  int ya = maxi(o.y0, sy0), yb = mini(o.y1, sy1);
  for (int y = ya; y < yb; y++) {
    Color *row = strip + (y - sy0) * W;
    const float py = y + 0.5f;
    const bool corner_rows = (y < o.box.y + band) || (y >= o.box.y + o.box.h - band);
    if (!stroke) {
      if (!corner_rows) {
        if (o.aux == 255) {
          for (int x = o.x0; x < o.x1; x++) row[x] = o.color;
        } else {
          for (int x = o.x0; x < o.x1; x++) row[x] = blend(row[x], o.color, o.aux);
        }
        continue;
      }
      // Away from the corners the top/bottom edges are pixel aligned: solid fill
      const int l = o.box.x + band, rr = o.box.x + o.box.w - band;
      for (int x = o.x0; x < o.x1; x++) {
        if (x >= l && x < rr) {
          row[x] = o.aux == 255 ? o.color : blend(row[x], o.color, o.aux);
          continue;
        }
        float d = sd_rbox(x + 0.5f, py, cx, cy, hw, hh, r);
        uint32_t a = cov_alpha(d, o.aux);
        if (a) row[x] = blend(row[x], o.color, a);
      }
    } else {
      for (int x = o.x0; x < o.x1; x++) {
        if (!corner_rows && x >= o.box.x + edge && x < o.box.x + o.box.w - edge) {
          x = o.box.x + o.box.w - edge - 1;
          continue;
        }
        float d = sd_rbox(x + 0.5f, py, cx, cy, hw, hh, r);
        float c = clampf(0.5f - d, 0, 1) - clampf(0.5f - (d + t), 0, 1);
        if (c > 0) row[x] = blend(row[x], o.color, (uint32_t)(c * 255 + 0.5f));
      }
    }
  }
}

void r_capsule(const Op &o, int sy0, int sy1) {
  const float x1 = o.f[0], y1 = o.f[1], x2 = o.f[2], y2 = o.f[3], rad = o.f[4];
  const float bax = x2 - x1, bay = y2 - y1;
  const float inv = 1.0f / (bax * bax + bay * bay + 1e-6f);
  int ya = maxi(o.y0, sy0), yb = mini(o.y1, sy1);
  for (int y = ya; y < yb; y++) {
    Color *row = strip + (y - sy0) * W;
    const float py = y + 0.5f;
    for (int x = o.x0; x < o.x1; x++) {
      float pax = x + 0.5f - x1, pay = py - y1;
      float h = clampf((pax * bax + pay * bay) * inv, 0, 1);
      float dx = pax - bax * h, dy = pay - bay * h;
      float d = sqrtf(dx * dx + dy * dy) - rad;
      if (d < 0.5f) row[x] = blend(row[x], o.color, cov_alpha(d));
    }
  }
}

void r_circle(const Op &o, int sy0, int sy1) {
  const float cx = o.f[0], cy = o.f[1], rad = o.f[2];
  int ya = maxi(o.y0, sy0), yb = mini(o.y1, sy1);
  for (int y = ya; y < yb; y++) {
    Color *row = strip + (y - sy0) * W;
    const float dy = y + 0.5f - cy;
    for (int x = o.x0; x < o.x1; x++) {
      float dx = x + 0.5f - cx;
      float d = sqrtf(dx * dx + dy * dy) - rad;
      if (d < 0.5f) row[x] = blend(row[x], o.color, cov_alpha(d));
    }
  }
}

void r_arc(const Op &o, int sy0, int sy1) {
  const float cx = o.f[0], cy = o.f[1], R = o.f[2], ht = o.f[3] * 0.5f;
  const float a0 = o.f[4], sweep = o.f[5];
  const float TWO_PI = 6.28318531f;
  const bool full = sweep >= TWO_PI - 1e-4f;
  // cap centres
  const float c0x = cx + R * sinf(a0), c0y = cy - R * cosf(a0);
  const float c1x = cx + R * sinf(a0 + sweep), c1y = cy - R * cosf(a0 + sweep);
  int ya = maxi(o.y0, sy0), yb = mini(o.y1, sy1);
  for (int y = ya; y < yb; y++) {
    Color *row = strip + (y - sy0) * W;
    const float py = y + 0.5f, dy = py - cy;
    for (int x = o.x0; x < o.x1; x++) {
      const float px = x + 0.5f, dx = px - cx;
      const float len = sqrtf(dx * dx + dy * dy);
      float d = fabsf(len - R) - ht;
      if (d >= 0.5f) continue;
      if (!full) {
        float ang = atan2f(dx, -dy);  // 0 at 12 o'clock, clockwise
        float rel = ang - a0;
        while (rel < 0) rel += TWO_PI;
        while (rel >= TWO_PI) rel -= TWO_PI;
        if (rel > sweep) {
          float e0x = px - c0x, e0y = py - c0y, e1x = px - c1x, e1y = py - c1y;
          float d0 = sqrtf(e0x * e0x + e0y * e0y), d1 = sqrtf(e1x * e1x + e1y * e1y);
          d = (d0 < d1 ? d0 : d1) - ht;
          if (d >= 0.5f) continue;
        }
      }
      row[x] = blend(row[x], o.color, cov_alpha(d));
    }
  }
}

void r_tri(const Op &o, int sy0, int sy1) {
  float vx[3] = {o.f[0], o.f[2], o.f[4]}, vy[3] = {o.f[1], o.f[3], o.f[5]};
  float area = (vx[1] - vx[0]) * (vy[2] - vy[0]) - (vy[1] - vy[0]) * (vx[2] - vx[0]);
  if (area < 0) { float t = vx[1]; vx[1] = vx[2]; vx[2] = t; t = vy[1]; vy[1] = vy[2]; vy[2] = t; }
  float nx[3], ny[3], nc[3];
  for (int i = 0; i < 3; i++) {
    int j = (i + 1) % 3;
    float ex = vx[j] - vx[i], ey = vy[j] - vy[i];
    float l = sqrtf(ex * ex + ey * ey) + 1e-6f;
    nx[i] = -ey / l; ny[i] = ex / l;  // inward normal for CCW in y-down coords
    nc[i] = -(nx[i] * vx[i] + ny[i] * vy[i]);
  }
  int ya = maxi(o.y0, sy0), yb = mini(o.y1, sy1);
  for (int y = ya; y < yb; y++) {
    Color *row = strip + (y - sy0) * W;
    const float py = y + 0.5f;
    for (int x = o.x0; x < o.x1; x++) {
      const float px = x + 0.5f;
      float m = 1e9f;
      for (int i = 0; i < 3; i++) {
        float s = nx[i] * px + ny[i] * py + nc[i];
        if (s < m) m = s;
      }
      float d = -m;
      if (d < 0.5f) row[x] = blend(row[x], o.color, cov_alpha(d));
    }
  }
}

void r_text(const Op &o, int sy0, int sy1) {
  const Font &f = g_fonts[o.aux];
  const char *s = text_arena + o.txt.off;
  const char *end = s + o.txt.len;
  int pen16 = o.txt.x * 16;
  while (s < end) {
    uint32_t cp = utf8_next(&s);
    const Glyph *g = font_glyph(f, cp);
    if (!g) g = font_glyph(f, '?');
    if (!g) continue;
    int gx = ((pen16 + 8) >> 4) + g->left;
    int gy = o.txt.y + g->top;
    pen16 += g->adv16;
    if (!g->w || gy >= sy1 || gy + g->h <= sy0) continue;
    const int stride = (g->w + 1) >> 1;
    const uint8_t *bmp = f.bitmap + g->offset;
    int ra = maxi(gy, sy0), rb = mini(gy + g->h, sy1);
    for (int y = ra; y < rb; y++) {
      Color *row = strip + (y - sy0) * W;
      const uint8_t *src = bmp + (y - gy) * stride;
      for (int i = 0; i < g->w; i++) {
        int x = gx + i;
        if (x < 0 || x >= W) continue;
        uint8_t v = (i & 1) ? (src[i >> 1] & 0x0F) : (src[i >> 1] >> 4);
        if (v) row[x] = blend(row[x], o.color, v * 17);
      }
    }
  }
}

uint32_t fnv(uint32_t h, const void *data, size_t n) {
  const uint8_t *p = (const uint8_t *)data;
  for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 16777619u; }
  return h;
}

}  // namespace

// --- font helpers ------------------------------------------------------------

const Glyph *font_glyph_impl(const Font &f, uint32_t cp) {
  int lo = 0, hi = f.count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) >> 1;
    uint32_t c = f.glyphs[mid].cp;
    if (c == cp) return &f.glyphs[mid];
    if (c < cp) lo = mid + 1; else hi = mid - 1;
  }
  return nullptr;
}

// --- public API --------------------------------------------------------------

void begin_frame(Color background) {
  op_count = 0;
  text_used = 0;
  bg_color = background;
  st.overflow = false;
}

void rect(int x, int y, int w, int h, Color c, uint8_t alpha) {
  Op *o = push(OP_RECT, x, y, x + w, y + h);
  if (!o) return;
  o->color = c; o->aux = alpha;
}

void rrect(int x, int y, int w, int h, int r, Color c, uint8_t alpha) {
  if (r <= 0) { rect(x, y, w, h, c, alpha); return; }
  if (r * 2 > w) r = w / 2;
  if (r * 2 > h) r = h / 2;
  Op *o = push(OP_RRECT, x, y, x + w, y + h);
  if (!o) return;
  o->color = c; o->aux = alpha;
  o->box.x = x; o->box.y = y; o->box.w = w; o->box.h = h; o->box.r = r; o->box.t = 0;
}

void rrect_stroke(int x, int y, int w, int h, int r, float t, Color c) {
  if (r * 2 > w) r = w / 2;
  if (r * 2 > h) r = h / 2;
  Op *o = push(OP_RSTROKE, x, y, x + w, y + h);
  if (!o) return;
  o->color = c; o->aux = 255;
  o->box.x = x; o->box.y = y; o->box.w = w; o->box.h = h; o->box.r = r; o->box.t = t;
}

void capsule(float x1, float y1, float x2, float y2, float radius, Color c) {
  float pad = radius + 1;
  Op *o = push(OP_CAPSULE, (int)floorf(fminf(x1, x2) - pad), (int)floorf(fminf(y1, y2) - pad),
               (int)ceilf(fmaxf(x1, x2) + pad), (int)ceilf(fmaxf(y1, y2) + pad));
  if (!o) return;
  o->color = c;
  o->f[0] = x1; o->f[1] = y1; o->f[2] = x2; o->f[3] = y2; o->f[4] = radius;
}

void circle(float cx, float cy, float r, Color c) {
  Op *o = push(OP_CIRCLE, (int)floorf(cx - r - 1), (int)floorf(cy - r - 1), (int)ceilf(cx + r + 1), (int)ceilf(cy + r + 1));
  if (!o) return;
  o->color = c;
  o->f[0] = cx; o->f[1] = cy; o->f[2] = r;
}

void arc(float cx, float cy, float radius, float thickness, float start_deg, float sweep_deg, Color c) {
  if (sweep_deg <= 0) return;
  float ext = radius + thickness * 0.5f + 1;
  Op *o = push(OP_ARC, (int)floorf(cx - ext), (int)floorf(cy - ext), (int)ceilf(cx + ext), (int)ceilf(cy + ext));
  if (!o) return;
  o->color = c;
  const float D2R = 0.0174532925f;
  if (sweep_deg > 360) sweep_deg = 360;
  o->f[0] = cx; o->f[1] = cy; o->f[2] = radius; o->f[3] = thickness;
  o->f[4] = start_deg * D2R; o->f[5] = sweep_deg * D2R;
}

void triangle(float x1, float y1, float x2, float y2, float x3, float y3, Color c) {
  Op *o = push(OP_TRI, (int)floorf(fminf(x1, fminf(x2, x3)) - 1), (int)floorf(fminf(y1, fminf(y2, y3)) - 1),
               (int)ceilf(fmaxf(x1, fmaxf(x2, x3)) + 1), (int)ceilf(fmaxf(y1, fmaxf(y2, y3)) + 1));
  if (!o) return;
  o->color = c;
  o->f[0] = x1; o->f[1] = y1; o->f[2] = x2; o->f[3] = y2; o->f[4] = x3; o->f[5] = y3;
}

int text_width(FontId fid, const char *s) {
  const Font &f = g_fonts[fid];
  int w16 = 0;
  while (*s) {
    const Glyph *g = font_glyph(f, utf8_next(&s));
    if (g) w16 += g->adv16;
  }
  return (w16 + 8) >> 4;
}

int text(int x, int baseline, FontId fid, Color c, const char *s, Align a) {
  int w = text_width(fid, s);
  if (a == CENTER) x -= w / 2;
  else if (a == RIGHT) x -= w;
  const Font &f = g_fonts[fid];
  int len = (int)strlen(s);
  if (len == 0) return 0;
  if (text_used + len > TEXT_ARENA) { st.overflow = true; return w; }
  Op *o = push(OP_TEXT, x - 4, baseline - f.ascent - 4, x + w + 4, baseline + f.descent + 4);
  if (!o) return w;
  o->color = c; o->aux = fid;
  o->txt.x = x; o->txt.y = baseline; o->txt.off = text_used; o->txt.len = len;
  memcpy(text_arena + text_used, s, len);
  text_used += len;
  return w;
}

int textf(int x, int baseline, FontId f, Color c, Align a, const char *fmt, ...) {
  char buf[96];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  return text(x, baseline, f, c, buf, a);
}

bool end_frame(uint16_t *fb, bool force) {
  uint32_t h = 2166136261u;
  h = fnv(h, &bg_color, sizeof bg_color);
  h = fnv(h, ops, sizeof(Op) * op_count);
  h = fnv(h, text_arena, text_used);
  st.ops = op_count;
  st.text_bytes = text_used;
  if (op_count > st.max_ops) st.max_ops = op_count;
  if (!force && h == last_hash) return false;
  last_hash = h;

  uint64_t t0 = hal::micros();
  for (int sy0 = 0; sy0 < H; sy0 += STRIP_H) {
    const int sy1 = sy0 + STRIP_H;
    for (int i = 0; i < W * STRIP_H; i++) strip[i] = bg_color;
    for (int i = 0; i < op_count; i++) {
      const Op &o = ops[i];
      if (o.y1 <= sy0 || o.y0 >= sy1) continue;
      switch (o.type) {
        case OP_RECT: r_rect(o, sy0, sy1); break;
        case OP_RRECT: r_rrect(o, sy0, sy1, false); break;
        case OP_RSTROKE: r_rrect(o, sy0, sy1, true); break;
        case OP_CAPSULE: r_capsule(o, sy0, sy1); break;
        case OP_CIRCLE: r_circle(o, sy0, sy1); break;
        case OP_ARC: r_arc(o, sy0, sy1); break;
        case OP_TRI: r_tri(o, sy0, sy1); break;
        case OP_TEXT: r_text(o, sy0, sy1); break;
      }
    }
    uint32_t *dst = (uint32_t *)(fb + sy0 * W);
    const uint32_t *src = (const uint32_t *)strip;
    for (int i = 0; i < W * STRIP_H / 2; i++) {
      uint32_t v = src[i];
      // byte-swap each 16-bit pixel
      dst[i] = ((v & 0x00FF00FFu) << 8) | ((v & 0xFF00FF00u) >> 8);
    }
  }
  st.render_us = (uint32_t)(hal::micros() - t0);
  return true;
}

const Stats &stats() { return st; }

}  // namespace gfx

// --- font.h free functions -------------------------------------------------------

const Glyph *font_glyph(const Font &f, uint32_t cp) { return gfx::font_glyph_impl(f, cp); }

uint32_t utf8_next(const char **ps) {
  const uint8_t *s = (const uint8_t *)*ps;
  uint32_t c = *s++;
  if (c >= 0xF0 && s[0] && s[1] && s[2]) {
    c = ((c & 0x07) << 18) | ((s[0] & 0x3F) << 12) | ((s[1] & 0x3F) << 6) | (s[2] & 0x3F);
    s += 3;
  } else if (c >= 0xE0 && s[0] && s[1]) {
    c = ((c & 0x0F) << 12) | ((s[0] & 0x3F) << 6) | (s[1] & 0x3F);
    s += 2;
  } else if (c >= 0xC0 && s[0]) {
    c = ((c & 0x1F) << 6) | (s[0] & 0x3F);
    s += 1;
  }
  *ps = (const char *)s;
  return c;
}
