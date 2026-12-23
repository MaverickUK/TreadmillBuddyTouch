#pragma once
#include <stdint.h>
#include "hal.h"

namespace sim {
extern uint32_t now_ms;
extern int64_t clock_base;
extern bool clock_ok;
extern int rf_count[4];
extern uint8_t flash[hal::STORE_SIZE];
extern uint8_t led_r, led_g, led_b, backlight_pct;
extern int64_t net_time;          // what a successful sync sets the clock to (0 = keep)
extern hal::NetError net_fail;    // make the next sync fail this way
extern int tones;                 // hal::tone() calls with a non-zero pitch
}  // namespace sim
