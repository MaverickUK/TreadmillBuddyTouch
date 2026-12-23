// Immediate-mode touch UI helpers: hit testing, shared widgets and icons.
#pragma once
#include <stdint.h>
#include "gfx/canvas.h"

namespace ui {

struct Rect {
  int x, y, w, h;
  bool contains(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

// --- input -------------------------------------------------------------------
void input(bool down, int x, int y, uint32_t now_ms);
bool clicked(const Rect &r);   // finger lifted inside r, having pressed inside r
bool held(const Rect &r);      // finger currently down inside r (pressed there)
bool repeat(const Rect &r);    // tap, then auto-repeat while held
bool touching();
void consume();                // ignore the current touch until the finger lifts
uint32_t idle_ms();            // time since the last touch
// True once when a touch has just landed on a control (or a held stepper has
// repeated): the app plays a click for it.
bool take_press_sound();

// --- widgets -------------------------------------------------------------------
using gfx::Color;

void press_overlay(const Rect &r, int radius);  // subtle highlight while held

bool back_button(int x, int y);
bool icon_button(const Rect &r, int radius, Color bg, void (*icon)(float, float, float, Color), Color fg);
bool fill_button(const Rect &r, int radius, Color bg, Color fg, FontId f, const char *label,
                 void (*icon)(float, float, float, Color) = nullptr);
bool outline_button(const Rect &r, int radius, Color line, Color fg, FontId f, const char *label);
bool step_button(const Rect &r, bool plus, Color bg = gfx::C::SURFACE2, int radius = 12);
int segmented(const Rect &r, const char *const *labels, int count, int selected);
void label_caps(int x, int baseline, const char *s, Color c = gfx::C::MUTED, gfx::Align a = gfx::LEFT);

// --- icons (centre x/y, nominal size, colour) -------------------------------------------
namespace icon {
void back(float cx, float cy, float s, Color c);
void forward(float cx, float cy, float s, Color c);
void play(float cx, float cy, float s, Color c);
void pause(float cx, float cy, float s, Color c);
void plus(float cx, float cy, float s, Color c);
void minus(float cx, float cy, float s, Color c);
void check(float cx, float cy, float s, Color c);
void arrow_up(float cx, float cy, float s, Color c);
void arrow_down(float cx, float cy, float s, Color c);
void clock(float cx, float cy, float s, Color c);
void bars(float cx, float cy, float s, Color c);
void calendar(float cx, float cy, float s, Color c);
void gear(float cx, float cy, float s, Color c);
void dots(float cx, float cy, float s, Color c);
void split(float cx, float cy, float s, Color c);
void copy(float cx, float cy, float s, Color c);
void trash(float cx, float cy, float s, Color c);
void info(float cx, float cy, float s, Color c);
void flame(float cx, float cy, float s, Color c);
void shuffle(float cx, float cy, float s, Color c);
void bookmark(float cx, float cy, float s, Color c);
void blocks(float cx, float cy, float s, Color c);
void stop(float cx, float cy, float s, Color c);
}  // namespace icon

}  // namespace ui
