#pragma once
#include <stdint.h>

namespace gfx {

typedef uint16_t Color;  // RGB565

constexpr Color rgb(uint32_t hex) {
  return (Color)((((hex >> 16) & 0xF8) << 8) | (((hex >> 8) & 0xFC) << 3) | ((hex & 0xFF) >> 3));
}

// Palette from the UI concepts (dark ground, cool -> warm speed ramp)
namespace C {
constexpr Color BG = rgb(0x0E1116);
constexpr Color SURFACE = rgb(0x171B22);
constexpr Color SURFACE2 = rgb(0x262C36);
constexpr Color LINE = rgb(0x2E3642);
constexpr Color GRABBER = rgb(0x3A4350);
constexpr Color PAST = rgb(0x3A4350);
constexpr Color TEXT = rgb(0xE8ECF1);
constexpr Color WHITE = rgb(0xFFFFFF);
constexpr Color TEXT2 = rgb(0xC5CCD6);
constexpr Color MUTED = rgb(0x9AA4B2);
constexpr Color MUTED2 = rgb(0x8B95A5);
constexpr Color DIM = rgb(0x5F6876);
constexpr Color ACCENT = rgb(0x4CC9F0);
constexpr Color ACCENT_INK = rgb(0x06202A);
constexpr Color GO = rgb(0x3DDC84);
constexpr Color GO_INK = rgb(0x08160D);
constexpr Color GO_SUB = rgb(0x123A22);
constexpr Color WARN = rgb(0xF4C542);
constexpr Color WARN_BG = rgb(0x2B2512);
constexpr Color DANGER = rgb(0xFF8A9A);
constexpr Color DANGER_LINE = rgb(0x4A2A30);
constexpr Color STREAK = rgb(0xFFB07A);
constexpr Color STREAK_BG = rgb(0x2A1E16);
constexpr Color GOAL_BG = rgb(0x13261B);
constexpr Color GOAL_TEXT = rgb(0x7FEBB0);
constexpr Color WEEK_DONE = rgb(0x3A6E80);
constexpr Color WEEK_SOME = rgb(0x2D3A47);
constexpr Color HEAT0 = rgb(0x1A1F27);
constexpr Color HEAT1 = rgb(0x1E4252);
constexpr Color HEAT2 = rgb(0x2C7A93);
}  // namespace C

// Speed colour ramp, speed in 0.1 km/h units
inline Color speed_color(int dk) {
  if (dk < 23) return rgb(0x4CC9F0);
  if (dk < 28) return rgb(0x6EE7A8);
  if (dk < 33) return rgb(0xF4C542);
  if (dk < 38) return rgb(0xFF9F4C);
  return rgb(0xFF6B81);
}

inline uint32_t speed_rgb888(int dk) {
  if (dk < 23) return 0x4CC9F0;
  if (dk < 28) return 0x6EE7A8;
  if (dk < 33) return 0xF4C542;
  if (dk < 38) return 0xFF9F4C;
  return 0xFF6B81;
}

}  // namespace gfx
