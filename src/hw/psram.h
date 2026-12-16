// PSRAM bring-up and a simple bump allocator for buffers that live there.
//
// Only core 0 may touch PSRAM: core 1 must keep running from SRAM alone so that
// flash writes on core 0 stay safe (see display.cpp). Never point DMA that
// can run during a flash write (the display, the RF transmitter) at PSRAM.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace psram {
constexpr uintptr_t BASE = 0x11000000;  // cached XIP window for CS1

size_t init();          // returns the detected size in bytes, 0 if none
size_t size();
size_t used();
void *alloc(size_t bytes);  // never freed; nullptr if out of space
uint32_t self_test(size_t bytes);  // mismatched words, 0 = pass
}  // namespace psram
