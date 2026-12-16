// Presto board bring-up used by main.cpp (the app only sees hal.h).
#pragma once
#include <stdint.h>

namespace board {

// Display: ST7701 driven by PIO/DMA from core 1, framebuffer in SRAM.
void display_init();
uint16_t *framebuffer();
void set_backlight_raw(uint8_t v);  // 0..255

// FT6236-class capacitive touch on I2C1.
void touch_init();
bool touch_read(int &x, int &y);   // true while a finger is down

void outputs_init();   // backlight is handled by the display; LEDs, buzzer, RF
void clock_init();

}  // namespace board
