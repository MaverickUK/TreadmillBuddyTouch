// Hardware abstraction used by the app layer.
//
// Implemented by src/hw/*.cpp on the Presto, and by tools/sim/hal_sim.cpp for
// the desktop simulator that renders screenshots of every screen.
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace hal {

// --- time ---------------------------------------------------------------------
uint32_t millis();
uint64_t micros();

// Wall clock in UTC, seconds since 1970-01-01 00:00 (local time is worked out
// in app/clock.h). The Presto has no battery-backed RTC; the always-on timer
// keeps time across soft resets and firmware updates, but not across power
// loss, so it's set from the internet (net_*) or by hand at power-up.
bool clock_valid();
int64_t clock_utc();
void clock_set_utc(int64_t utc);

// --- treadmill remote (433MHz OOK transmitter on the Qw/ST port) -----------------
enum class RfCode : uint8_t { Start, Stop, SpeedUp, SpeedDown };
// Begins transmitting one button press (lead sync + `repeats` copies of the
// captured code). Non-blocking; returns false if a press is still in flight.
bool rf_send(RfCode code, uint8_t repeats);
bool rf_busy();

// --- persistent storage (a region of the QSPI flash) -------------------------------
constexpr uint32_t STORE_SECTOR = 4096;
constexpr uint32_t STORE_PAGE = 256;
constexpr uint32_t STORE_SIZE = 512 * 1024;
void store_read(uint32_t offset, void *dst, size_t len);
void store_erase(uint32_t offset, size_t len);          // sector aligned
void store_program(uint32_t offset, const void *src, size_t len);  // page aligned

// --- outputs --------------------------------------------------------------------
void backlight(uint8_t percent);
void leds(uint8_t r, uint8_t g, uint8_t b);   // all 7 rear LEDs
void leds_each(const uint32_t *rgb, int n);   // per LED, 0xRRGGBB, n <= 7
void tone(uint16_t hz, uint16_t ms);            // piezo, non-blocking
void tone_update();                             // call every frame
// A short tick for touch feedback, timed in microseconds by a hardware alarm
// (tones only change once a frame). duty is the drive level, 1-50 %.
void click(uint16_t hz, uint16_t us, uint8_t duty);

// --- Wi-Fi (CYW43439), used only to set the clock over NTP -----------------------------
// net_sync() powers the radio up if needed, joins the network, gets an address,
// asks NTP for the time (and sets the clock), then leaves the network. Everything
// is non-blocking apart from the first power-up (~0.5 s); call net_poll() every frame.
enum class NetState : uint8_t { Idle, Joining, Querying, Synced, Failed, Scanning };
enum class NetError : uint8_t { None, NoHardware, NoNetwork, BadPassword, JoinFailed, NoAddress, NoTime };
struct NetStatus {
  NetState state;
  NetError error;
  uint32_t ip;          // IPv4 address while joined (network byte order), else 0
  int64_t synced_utc;   // clock value set by the last successful sync, 0 if none
};
struct NetAp {
  char ssid[33];
  int8_t rssi;
  uint8_t secure;
};
bool net_available();                              // PSRAM and radio present
void net_sync(const char *ssid, const char *password);
void net_scan();                                   // results via net_scan_results()
int net_scan_results(NetAp *out, int max);         // strongest first, de-duplicated
void net_cancel();
void net_poll();
NetStatus net_status();

}  // namespace hal
