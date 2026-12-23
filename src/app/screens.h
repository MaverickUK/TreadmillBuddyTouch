// Screen drawing functions and the state they share.
#pragma once
#include <stdint.h>

#include "app/app.h"
#include "app/programme.h"
#include "gfx/canvas.h"
#include "ui/ui.h"

struct EditorState {
  Programme p;
  int sel = 0;
  int panel = 0;       // 0 segment, 1 total time, 2 block length, 3 speed range
  int slot = -1;       // saved slot being edited, or -1
  bool live = false;   // editing the rest of a walk in progress
  int locked = 0;      // live mode: segments before this can't change
};
extern EditorState g_ed;

struct StatsState {
  int view = 0;        // 0 week, 1 month, 2 year
  int32_t sel_day = -1;
  int month_back = 0;  // months before the current one
  int year_back = 0;
};
extern StatsState g_stats;

extern int g_settings_tab;
extern int64_t g_clock_edit;
extern bool g_clock_manual;      // clock screen: user chose to set it by hand
extern Screen g_wifi_back;       // where the Wi-Fi screens return to
extern char g_wifi_pick[33];     // network chosen on the Wi-Fi list

void wifi_open(Screen back);

void editor_open(const Programme &p, int slot, bool live);

void draw_clock_set(uint32_t now);
void draw_home(uint32_t now);
void draw_programmes(uint32_t now);
void draw_editor(uint32_t now);
void draw_segment(uint32_t now);
void draw_walk(uint32_t now);
void draw_complete(uint32_t now);
void draw_stats(uint32_t now);
void draw_settings(uint32_t now);
void draw_wifi(uint32_t now);
void draw_wifi_password(uint32_t now);
void spinner(int cx, int cy, int r, uint32_t now, gfx::Color c = gfx::C::ACCENT);

// --- shared helpers (widgets.cpp) -------------------------------------------------
const char *fmt_dk(int dk);                  // "3.5"
const char *fmt_km(float metres);            // "2.41"
const char *fmt_mmss(int secs);              // "18:18" or "1:05:00"
const char *fmt_duration(uint32_t secs);     // "41 min" / "6h 06m"
const char *fmt_hm(int hour, int minute);    // 12-hour clock: "9:54pm"
int hour12(int hour);                        // 0..23 -> 12, 1..11, 12, 1..11
const char *ampm(int hour);                  // "am" / "pm"
int32_t today();                             // days since 1970, local

struct ProfileStyle {
  int base_dk = 5;          // speed drawn at height 0
  int top_dk = 60;          // speed drawn at full height
  int gap = 4;
  int radius = 4;
  int past = -1;            // segments before this drawn grey
  int highlight = -1;       // outlined segment
  int select = -1;          // picked segment: accent outline and its speed above
  int dim_except = -1;      // if >=0 every other bar drawn faded
  bool future_faded = false;
  bool labels = false;
};
// Draws a programme as speed-coloured bars, widths proportional to minutes.
// Returns nothing; bar i spans bar_x(i).. for hit testing.
void draw_profile(const Programme &p, int x, int bottom, int w, int hmax, const ProfileStyle &s);
void profile_bar_span(const Programme &p, int x, int w, int gap, int i, int &bx, int &bw);

void header(const char *title, Screen back_to);
