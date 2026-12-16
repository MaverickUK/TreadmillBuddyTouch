// Application: screen routing and per-frame update.
#pragma once
#include <stdint.h>

enum class Screen : uint8_t { ClockSet, Home, Programmes, Editor, Segment, Walk, Complete, Stats, Settings, Wifi, WifiPassword };

void app_init();
void app_frame(uint32_t now);      // call after ui::input()
Screen app_screen();
void app_go(Screen s);
void app_toast(const char *msg);
const char *app_screen_name();

// Rear-LED test patterns (Settings > Test). They run for a few seconds, then the
// normal LED behaviour resumes.
enum class LedTest : uint8_t { None, Red, Green, Blue, White, Rainbow, Chase };
void app_led_test(LedTest t);
LedTest app_led_test_active();
