// Persistent data in a 512KB region at the top of flash:
//
//   0x00000  header (format marker)
//   0x01000  settings, copy A   } written alternately, newest valid copy wins
//   0x02000  settings, copy B   }
//   0x03000  checkpoint ring (2 sectors) - in-progress walk, saved every minute
//   0x08000  session log ring (120 sectors x 128 records of 32 bytes)
#pragma once
#include <stdint.h>
#include "app/programme.h"

constexpr int SAVED_SLOTS = 6;

struct Settings {
  // treadmill / remote
  uint8_t tap_dk = 1;          // speed change per remote press (0.1 km/h)
  uint8_t start_dk = 5;        // belt speed after START
  uint8_t start_delay_s = 5;   // belt's own start countdown
  uint8_t rf_repeats = 6;      // code copies per press
  uint16_t gap_ms = 150;       // pause between presses
  uint8_t min_dk = 10;
  uint8_t max_dk = 60;
  // alerts
  uint8_t countdown_s = 5;
  uint8_t chime = 0;           // off by default; the Test tab still sounds the buzzer
  uint8_t led_mode = 1;        // 0 off, 1 speed colour
  uint8_t led_level = 40;      // percent
  // goals
  uint16_t goal_m = 8000;      // about 5 miles
  uint8_t weight_kg = 75;
  // display
  uint8_t brightness = 90;
  uint8_t dim_min = 5;         // 0 = never
  uint8_t _pad[3] = {0, 0, 0};
  uint32_t last_epoch = 0;     // last known wall clock, to pre-fill the clock screen
  // programmes
  Programme last;              // last programme walked, with edits
  uint8_t has_last = 0;
  uint8_t saved_used[SAVED_SLOTS] = {0};
  uint8_t _pad2 = 0;
  Programme saved[SAVED_SLOTS];
  // --- added in 2.1: new fields go on the end, older blobs load with defaults ---
  uint8_t tz = 0;              // index into clock.cpp's zone list (0 = UK)
  uint8_t wifi_sync = 1;       // set the clock from the internet
  uint8_t _pad3[2] = {0, 0};
  char wifi_ssid[33] = {0};
  char wifi_pass[64] = {0};    // kept only in the Presto's own flash
  uint8_t _pad4[3] = {0, 0, 0};
  // --- added in 2.2 ---
  uint8_t off_min = 15;        // screen fully off after this long idle with no walk; 0 = never
  uint8_t tap_sound = 1;       // click when an on-screen control is pressed
  uint8_t _pad5[2] = {0, 0};
};
// Settings saved by firmware before 2.2 end here (see settings_load's migration).
constexpr uint32_t SETTINGS_SIZE_2_1 = 892;

struct SessionRecord {
  uint16_t magic;
  uint16_t seq;
  uint32_t start;      // local epoch seconds
  uint16_t dur_s;
  uint16_t dist_m;
  uint8_t pattern;
  uint8_t avg_dk;
  uint8_t max_dk;
  uint8_t flags;       // bit0 completed, bit1 recovered after power loss
  uint16_t kcal;
  uint8_t _r[2];
  char name[12];
};
static_assert(sizeof(SessionRecord) == 32, "record size");

struct Checkpoint {
  uint32_t magic;
  uint32_t seq;
  uint32_t start;
  uint32_t elapsed_s;
  uint32_t dist_m;
  uint16_t kcal;
  uint8_t active;
  uint8_t pattern;
  uint8_t max_dk;
  uint8_t _r[3];
  char name[16];
  uint8_t _pad[20];
};
static_assert(sizeof(Checkpoint) == 64, "checkpoint size");

extern Settings g_settings;

void store_init();                 // formats the region on first boot
void settings_load();
void settings_save();              // immediate
void settings_touch();             // mark dirty; saved after a short delay
void settings_tick(uint32_t now);

typedef void (*RecordVisitor)(const SessionRecord &r, void *ctx);
void log_scan(RecordVisitor v, void *ctx);
void log_append(SessionRecord &r);
void log_clear();

void checkpoint_write(const Checkpoint &c);
bool checkpoint_latest(Checkpoint &c);   // most recent, if any
