#pragma once
#include <stdint.h>
#include "font_ids.h"

// Pre-rendered 4-bit anti-aliased glyphs (see tools/gen_fonts.py).
struct Glyph {
  uint16_t cp;       // unicode code point
  uint32_t offset;   // into the font's bitmap, rows packed 2 px per byte
  uint8_t w, h;
  int8_t left;       // x offset from pen position
  int8_t top;        // y offset of the first row from the baseline (negative = up)
  uint16_t adv16;    // advance in 1/16 px
};

struct Font {
  const Glyph *glyphs;
  const uint8_t *bitmap;
  uint16_t count;
  uint8_t ascent, descent, cap, size;
};

extern const Font g_fonts[F_COUNT];

const Glyph *font_glyph(const Font &f, uint32_t cp);

// Decodes one UTF-8 code point and advances *s.
uint32_t utf8_next(const char **s);
