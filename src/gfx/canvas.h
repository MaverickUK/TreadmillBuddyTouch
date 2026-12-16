// Immediate-mode vector canvas with a strip rasteriser.
//
// Each frame the UI records a display list (rects, rounded rects, arcs, text...).
// end_frame() hashes the list; if anything changed it rasterises the screen in
// horizontal strips into a small buffer and copies each finished strip into
// the framebuffer. Every pixel is written once with its final value, so there
// is no flicker even though the panel scans straight out of that framebuffer.
#pragma once
#include <stdint.h>
#include "gfx/colors.h"
#include "gfx/font.h"

namespace gfx {

constexpr int W = 480;
constexpr int H = 480;

enum Align : uint8_t { LEFT, CENTER, RIGHT };

void begin_frame(Color background);

void rect(int x, int y, int w, int h, Color c, uint8_t alpha = 255);
void rrect(int x, int y, int w, int h, int r, Color c, uint8_t alpha = 255);
void rrect_stroke(int x, int y, int w, int h, int r, float thickness, Color c);
void capsule(float x1, float y1, float x2, float y2, float radius, Color c);
void circle(float cx, float cy, float r, Color c);
// Ring segment. Angles in degrees, 0 = 12 o'clock, clockwise. Round caps.
void arc(float cx, float cy, float radius, float thickness, float start_deg, float sweep_deg, Color c);
void triangle(float x1, float y1, float x2, float y2, float x3, float y3, Color c);

// Draws UTF-8 text with its baseline at y. Returns the advance width.
int text(int x, int baseline, FontId f, Color c, const char *s, Align a = LEFT);
int textf(int x, int baseline, FontId f, Color c, Align a, const char *fmt, ...)
    __attribute__((format(printf, 6, 7)));
int text_width(FontId f, const char *s);

// Rasterises into fb (480x480, byte-swapped RGB565 as the ST7701 driver
// expects) if the display list differs from the last frame or force is set.
// Returns true if pixels were written.
bool end_frame(uint16_t *fb, bool force = false);

// Statistics for the debug console
struct Stats {
  uint16_t ops, text_bytes, max_ops;
  uint32_t render_us;
  bool overflow;
};
const Stats &stats();

}  // namespace gfx
