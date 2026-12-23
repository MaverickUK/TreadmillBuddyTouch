// Treadmill Buddy Pro - native firmware for the Pimoroni Presto.
//
// Core 0: touch, app logic, rendering, USB console.
// Core 1: the ST7701 display (PIO + DMA + interrupts, RAM-resident only).
//
// USB serial console (115200, any baud) - used by tools/presto.py:
//   shot            dump the framebuffer (raw RGB565, byte-swapped)
//   tap X Y         simulate a tap      down X Y / up   press and release
//   stat            screen, render time, display-list size
//   rf start|stop|up|down   send one remote press
//   click [HZ US DUTY]      play the touch click with these values
//   settime EPOCH   set the clock (UTC, seconds since 1970)
//   wifi SSIDHEX PASSHEX   save Wi-Fi details (hex-encoded UTF-8) and sync now
//   net             Wi-Fi / clock sync status (never prints the password)
//   psram [KB]      PSRAM pattern test, across a flash write
//   reboot          watchdog reboot
//   bootsel         reboot into the UF2 bootloader
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app/app.h"
#include "app/clock.h"
#include "app/netsync.h"
#include "app/session.h"
#include "app/treadmill.h"
#include "gfx/canvas.h"
#include "hal.h"
#include "hw/board.h"
#include "hw/psram.h"
#include "app/store.h"
#include "hardware/watchdog.h"
#include "pico/bootrom.h"
#include "pico/stdlib.h"
#include "ui/ui.h"

extern int64_t g_clock_edit;  // app/screens_home.cpp

namespace {

uint32_t boot_fails = 0;   // failed boots just before this one (0, or 1 = safe mode)

// Core 0 stack high-water mark: the free part of the stack is painted at boot and
// the console reports how much has ever been used.
extern "C" uint32_t __StackBottom, __StackTop;
constexpr uint32_t STACK_PAINT = 0x5AC4DEAD;

void __attribute__((noinline)) stack_paint() {
  uint32_t *sp;
  asm volatile("mov %0, sp" : "=r"(sp));
  for (uint32_t *p = &__StackBottom; p < sp - 16; p++) *p = STACK_PAINT;
}

uint32_t stack_used() {
  uint32_t *p = &__StackBottom;
  while (p < &__StackTop && *p == STACK_PAINT) p++;
  return (uint32_t)((uint8_t *)&__StackTop - (uint8_t *)p);
}

// Injected touches from the console
int inj_state = 0;   // 0 none, 1 down, 2 tap pending release
int inj_x = 0, inj_y = 0, inj_frames = 0;

char line[256];
int line_len = 0;
uint32_t frames = 0, renders = 0, fps_t0 = 0;
float fps = 0;

void cmd_shot() {
  const uint16_t *fb = board::framebuffer();
  printf("SHOT %d\n", 480 * 480 * 2);
  fflush(stdout);
  const uint8_t *p = (const uint8_t *)fb;
  const int total = 480 * 480 * 2;
  for (int off = 0; off < total; off += 512) {
    int n = total - off < 512 ? total - off : 512;
    fwrite(p + off, 1, n, stdout);
  }
  fflush(stdout);
  printf("\nEND\n");
}

// Decodes hex into out (NUL-terminated); false if malformed or too long.
bool unhex(const char *h, char *out, size_t cap) {
  size_t n = strlen(h);
  if (n % 2 || n / 2 >= cap) return false;
  for (size_t i = 0; i < n / 2; i++) {
    unsigned v;
    if (sscanf(h + 2 * i, "%2x", &v) != 1) return false;
    out[i] = (char)v;
  }
  out[n / 2] = 0;
  return true;
}

void handle(char *s) {
  char *cmd = strtok(s, " ");
  if (!cmd) return;
  if (!strcmp(cmd, "shot")) {
    cmd_shot();
  } else if (!strcmp(cmd, "tap") || !strcmp(cmd, "down")) {
    char *a = strtok(nullptr, " "), *b = strtok(nullptr, " ");
    if (!a || !b) return;
    inj_x = atoi(a);
    inj_y = atoi(b);
    inj_state = !strcmp(cmd, "tap") ? 2 : 1;
    inj_frames = 0;
    printf("ok\n");
  } else if (!strcmp(cmd, "up")) {
    inj_state = 0;
    printf("ok\n");
  } else if (!strcmp(cmd, "stat")) {
    const gfx::Stats &st = gfx::stats();
    printf("screen=%s fps=%.1f renders=%lu render_us=%lu ops=%u/%u text=%u overflow=%d session=%d belt=%d target=%d presses=%lu\n",
           app_screen_name(), fps, (unsigned long)renders, (unsigned long)st.render_us, st.ops, st.max_ops, st.text_bytes,
           st.overflow, (int)g_session.state, g_treadmill.speed(), g_treadmill.target(),
           (unsigned long)g_treadmill.presses_sent());
  } else if (!strcmp(cmd, "click")) {
    // click HZ US DUTY - audition the touch click without reflashing
    char *a = strtok(nullptr, " "), *b = strtok(nullptr, " "), *c = strtok(nullptr, " ");
    int hz = a ? atoi(a) : 1200, us = b ? atoi(b) : 1000, duty = c ? atoi(c) : 10;
    hal::click((uint16_t)hz, (uint16_t)us, (uint8_t)duty);
    printf("click %d Hz %d us %d%%\n", hz, us, duty);
  } else if (!strcmp(cmd, "rf")) {
    char *a = strtok(nullptr, " ");
    if (!a) return;
    if (!strcmp(a, "start")) g_treadmill.raw(hal::RfCode::Start);
    else if (!strcmp(a, "stop")) g_treadmill.raw(hal::RfCode::Stop);
    else if (!strcmp(a, "up")) g_treadmill.raw(hal::RfCode::SpeedUp);
    else if (!strcmp(a, "down")) g_treadmill.raw(hal::RfCode::SpeedDown);
    printf("ok\n");
  } else if (!strcmp(cmd, "settime")) {
    char *a = strtok(nullptr, " ");
    if (!a) return;
    hal::clock_set_utc(atoll(a));  // UTC; the screens show local time
    g_clock_edit = local_now();
    printf("ok\n");
  } else if (!strcmp(cmd, "wifi")) {
    char *a = strtok(nullptr, " "), *b = strtok(nullptr, " ");
    char ssid[33], pass[64];
    if (!a || !unhex(a, ssid, sizeof ssid) || !unhex(b ? b : "", pass, sizeof pass)) {
      printf("usage: wifi SSIDHEX PASSHEX\n");
      return;
    }
    strcpy(g_settings.wifi_ssid, ssid);
    memset(g_settings.wifi_pass, 0, sizeof g_settings.wifi_pass);
    strcpy(g_settings.wifi_pass, pass);
    g_settings.wifi_sync = 1;
    settings_save();
    netsync_start(true);
    printf("ok saved '%s', syncing - check with: net\n", ssid);
  } else if (!strcmp(cmd, "net")) {
    hal::NetStatus st = hal::net_status();
    static const char *const states[] = {"idle", "joining", "querying", "synced", "failed", "scanning"};
    uint32_t ip = st.ip;
    printf("net state=%s error=\"%s\" ssid=\"%s\" ip=%lu.%lu.%lu.%lu synced_utc=%lld clock_valid=%d local=%lld tz=%d psram=%u attempts=%lu\n",
           states[(int)st.state], st.error == hal::NetError::None ? "" : net_error_text(st.error),
           g_settings.wifi_ssid, (unsigned long)(ip & 255), (unsigned long)(ip >> 8 & 255),
           (unsigned long)(ip >> 16 & 255), (unsigned long)(ip >> 24), (long long)st.synced_utc,
           hal::clock_valid(), (long long)local_now(), g_settings.tz, (unsigned)psram::size(),
           (unsigned long)netsync_attempts());
  } else if (!strcmp(cmd, "psram")) {
    // Pattern test, then a flash write (settings save) and a second pass to show
    // PSRAM contents survive flash operations.
    char *a = strtok(nullptr, " ");
    size_t kb = a ? (size_t)atoi(a) : 1024;
    uint32_t t0 = hal::millis();
    uint32_t bad1 = psram::self_test(kb * 1024);
    volatile uint32_t *probe = (volatile uint32_t *)(psram::BASE + psram::size() - 4);
    uint32_t before = *probe;
    settings_save();
    uint32_t after = *probe;
    uint32_t bad2 = psram::self_test(kb * 1024);
    if (boot_fails) printf("safe mode: PSRAM skipped because the previous boot hung\n");
    printf("psram size=%u used=%u test_kb=%u bad=%lu flash_ok=%d bad_after_flash=%lu ms=%lu\n", (unsigned)psram::size(),
           (unsigned)psram::used(), (unsigned)kb, (unsigned long)bad1, before == after, (unsigned long)bad2,
           (unsigned long)(hal::millis() - t0));
  } else if (!strcmp(cmd, "boot")) {
    printf("boot fails=%lu safe_mode=%d psram=%u uptime_ms=%lu stack_used=%lu/%lu\n", (unsigned long)boot_fails,
           boot_fails != 0, (unsigned)psram::size(), (unsigned long)hal::millis(), (unsigned long)stack_used(),
           (unsigned long)((uint8_t *)&__StackTop - (uint8_t *)&__StackBottom));
  } else if (!strcmp(cmd, "reboot")) {
    printf("rebooting\n");
    fflush(stdout);
    sleep_ms(100);
    watchdog_hw->scratch[0] = 0;  // a requested reboot isn't a failed boot
    watchdog_reboot(0, 0, 0);
  } else if (!strcmp(cmd, "bootsel")) {
    printf("rebooting to bootloader\n");
    fflush(stdout);
    sleep_ms(100);
    watchdog_hw->scratch[0] = 0;
    watchdog_disable();
    reset_usb_boot(0, 0);
  } else {
    printf("unknown command\n");
  }
}

void poll_console() {
  for (int i = 0; i < 64; i++) {
    int c = getchar_timeout_us(0);
    if (c < 0) return;
    if (c == '\r' || c == '\n') {
      line[line_len] = 0;
      if (line_len) handle(line);
      line_len = 0;
    } else if (line_len < (int)sizeof line - 1) {
      line[line_len++] = (char)c;
    }
  }
}

// --- boot guard ----------------------------------------------------------------------
// The watchdog runs from the very start. While boot_guard is armed (the first
// GUARD_MS after reset), a watchdog reset counts as a failed boot; after two in a
// row the Presto restarts into its UF2 bootloader instead, so a firmware that hangs
// early can always be replaced from the PC without pressing BOOT/RESET.
// Watchdog scratch 0-1 are ours; the SDK uses 4-7 for watchdog_reboot().
constexpr uint32_t GUARD_MAGIC = 0x7B00B007;
constexpr uint32_t GUARD_MS = 20000;
constexpr uint32_t WATCHDOG_MS = 8000;
bool guard_armed = false;

void boot_guard_begin() {
  uint32_t fails = 0;
  if (watchdog_caused_reboot() && watchdog_hw->scratch[0] == GUARD_MAGIC) fails = watchdog_hw->scratch[1] + 1;
  if (fails >= 2) {
    watchdog_hw->scratch[0] = 0;
    watchdog_disable();
    reset_usb_boot(0, 0);
  }
  watchdog_hw->scratch[0] = GUARD_MAGIC;
  watchdog_hw->scratch[1] = fails;
  boot_fails = fails;
  guard_armed = true;
  watchdog_enable(WATCHDOG_MS, true);
}

void boot_guard_tick(uint32_t now) {
  watchdog_update();
  if (guard_armed && now > GUARD_MS) {
    watchdog_hw->scratch[0] = 0;
    guard_armed = false;
  }
}

}  // namespace

int main() {
  stack_paint();
  boot_guard_begin();
  stdio_init_all();
  // Safe mode: if the last boot hung, start without PSRAM (and so without Wi-Fi)
  // rather than risk the same hang; the console reports it.
  if (boot_fails == 0) psram::init();
  board::clock_init();
  board::outputs_init();
  board::touch_init();
  board::display_init();
  app_init();

  uint16_t *fb = board::framebuffer();
  uint32_t next = hal::millis();
  fps_t0 = next;

  while (true) {
    uint32_t now = hal::millis();
    boot_guard_tick(now);

    int x = 0, y = 0;
    bool down = board::touch_read(x, y);
    if (inj_state) {
      down = true;
      x = inj_x;
      y = inj_y;
      if (inj_state == 2 && ++inj_frames > 2) {
        inj_state = 0;
        down = false;
      }
    }
    ui::input(down, x, y, now);
    app_frame(now);
    if (gfx::end_frame(fb)) renders++;

    poll_console();

    frames++;
    if (now - fps_t0 >= 2000) {
      fps = frames * 1000.0f / (now - fps_t0);
      frames = 0;
      fps_t0 = now;
    }

    // ~40 fps cap; rendering only happens when something changed
    next += 25;
    int32_t wait = (int32_t)(next - hal::millis());
    if (wait > 0) sleep_ms(wait);
    else next = hal::millis();
  }
}
