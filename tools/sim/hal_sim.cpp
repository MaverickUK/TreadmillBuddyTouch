// Desktop implementation of hal.h for the screenshot simulator.
#include <string.h>

#include "hal.h"
#include "sim.h"

namespace sim {
uint32_t now_ms = 0;
int64_t clock_base = 0;
bool clock_ok = false;
int rf_count[4] = {0, 0, 0, 0};
uint8_t flash[hal::STORE_SIZE];
uint8_t led_r, led_g, led_b, backlight_pct;
int64_t net_time = 0;
hal::NetError net_fail = hal::NetError::None;
int tones = 0;
}  // namespace sim

namespace hal {

uint32_t millis() { return sim::now_ms; }
uint64_t micros() { return (uint64_t)sim::now_ms * 1000; }

bool clock_valid() { return sim::clock_ok; }
int64_t clock_utc() { return sim::clock_base + sim::now_ms / 1000; }
void clock_set_utc(int64_t e) {
  sim::clock_base = e - sim::now_ms / 1000;
  sim::clock_ok = true;
}

static uint32_t rf_busy_until = 0;
bool rf_send(RfCode code, uint8_t) {
  if (rf_busy()) return false;
  sim::rf_count[(int)code]++;
  rf_busy_until = sim::now_ms + 200;
  return true;
}
bool rf_busy() { return (int32_t)(rf_busy_until - sim::now_ms) > 0; }

void store_read(uint32_t off, void *dst, size_t len) { memcpy(dst, sim::flash + off, len); }
void store_erase(uint32_t off, size_t len) { memset(sim::flash + off, 0xFF, len); }
void store_program(uint32_t off, const void *src, size_t len) {
  const uint8_t *s = (const uint8_t *)src;
  for (size_t i = 0; i < len; i++) sim::flash[off + i] &= s[i];
}

void backlight(uint8_t p) { sim::backlight_pct = p; }
void leds(uint8_t r, uint8_t g, uint8_t b) { sim::led_r = r; sim::led_g = g; sim::led_b = b; }
void leds_each(const uint32_t *rgb, int n) {
  if (n > 0) { sim::led_r = rgb[0] >> 16; sim::led_g = rgb[0] >> 8; sim::led_b = rgb[0]; }
}
void tone(uint16_t hz, uint16_t) { if (hz) sim::tones++; }
void tone_update() {}
void click(uint16_t, uint16_t, uint8_t) { sim::tones++; }

// Scripted Wi-Fi: joins in 1.5 s, gets the time 1 s later (or fails with
// sim::net_fail); a scan takes 1.2 s and finds a fixed list.
static NetStatus net{NetState::Idle, NetError::None, 0, 0};
static uint32_t net_t0 = 0;
bool net_available() { return true; }
void net_sync(const char *, const char *) {
  net = {NetState::Joining, NetError::None, 0, net.synced_utc};
  net_t0 = sim::now_ms;
}
void net_scan() {
  net.state = NetState::Scanning;
  net_t0 = sim::now_ms;
}
int net_scan_results(NetAp *out, int max) {
  static const NetAp aps[] = {{"HomeNet", -48, 1}, {"HomeNet-5G", -61, 1}, {"Neighbour", -70, 1},
                              {"VM5521983", -77, 1}, {"Guest", -80, 0}, {"DIRECT-4F-HP Envy", -86, 1}};
  int n = 0;
  for (const NetAp &a : aps) if (n < max) out[n++] = a;
  return n;
}
void net_cancel() { net.state = NetState::Idle; }
void net_poll() {
  uint32_t t = sim::now_ms - net_t0;
  if (net.state == NetState::Scanning && t > 1200) net.state = NetState::Idle;
  if (net.state == NetState::Joining && t > 1500) {
    if (sim::net_fail == NetError::BadPassword || sim::net_fail == NetError::NoNetwork) {
      net.state = NetState::Failed;
      net.error = sim::net_fail;
    } else {
      net.state = NetState::Querying;
      net.ip = 0x2A01A8C0;
    }
  }
  if (net.state == NetState::Querying && t > 2500) {
    if (sim::net_fail == NetError::NoTime) {
      net.state = NetState::Failed;
      net.error = NetError::NoTime;
    } else {
      clock_set_utc(sim::net_time ? sim::net_time : clock_utc());
      net.state = NetState::Synced;
      net.synced_utc = clock_utc();
    }
    net.ip = 0;
  }
}
NetStatus net_status() { return net; }

}  // namespace hal
