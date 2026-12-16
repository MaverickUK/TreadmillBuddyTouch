// ST7701 480x480 panel, driven by Pimoroni's PIO/DMA driver (MIT) on core 1.
//
// Core 1 only ever runs RAM-resident code once the panel is up: the driver's
// ISRs are __not_in_flash and the idle loop below is too. That means core 0 can
// erase/program flash at any time without the SDK's multicore lockout (which
// would disable core 1's interrupts and break the display timing).
#include <new>

#include "hw/board.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"
#include "st7701.hpp"

using namespace pimoroni;

namespace {

constexpr int WIDTH = 480;
constexpr int HEIGHT = 480;

__attribute__((section(".uninitialized_data"))) uint16_t fb[WIDTH * HEIGHT];
alignas(ST7701) uint8_t lcd_storage[sizeof(ST7701)];
ST7701 *lcd = nullptr;

void __not_in_flash_func(core1_idle)() {
  while (true) __wfe();
}

void core1_entry() {
  lcd->init();
  multicore_fifo_push_blocking(1);
  core1_idle();
}

}  // namespace

namespace board {

void display_init() {
  for (int i = 0; i < WIDTH * HEIGHT; i++) fb[i] = 0;
  lcd = new (lcd_storage) ST7701(WIDTH, HEIGHT, ROTATE_0,
                                 SPIPins{spi1, PRESTO_LCD_SPI_CS, PRESTO_LCD_SPI_CLK, PRESTO_LCD_SPI_DAT, PIN_UNUSED,
                                         PIN_UNUSED, PRESTO_BACKLIGHT},
                                 fb, nullptr, PRESTO_LCD_D0, PRESTO_LCD_HSYNC, PRESTO_LCD_VSYNC, PRESTO_LCD_DE,
                                 PRESTO_LCD_DOTCLK);
  multicore_launch_core1(core1_entry);
  multicore_fifo_pop_blocking();
}

uint16_t *framebuffer() { return fb; }

void set_backlight_raw(uint8_t v) {
  if (lcd) lcd->set_backlight(v);
}

}  // namespace board
