// Wi-Fi for setting the clock: CYW43439 (poll mode, core 0 only), lwIP, SNTP.
//
// net_sync() runs join -> DHCP -> NTP -> leave as a small state machine driven
// from net_poll() every frame. The radio is powered up once, on first use, and
// stays idle (not associated) between syncs.
#include <string.h>

#include "hal.h"
#include "hardware/watchdog.h"
#include "hw/psram.h"
#include "lwip/apps/sntp.h"
#include "lwip/netif.h"
#include "pico/cyw43_arch.h"

extern "C" {
void *g_lwip_heap = nullptr;
}

namespace {

constexpr uint32_t JOIN_TIMEOUT_MS = 25000;   // includes DHCP
constexpr uint32_t NTP_TIMEOUT_MS = 15000;
constexpr int MAX_APS = 16;

enum class Phase : uint8_t { Off, Join, Ntp, Scan };

bool inited = false, init_failed = false;
Phase phase = Phase::Off;
uint32_t phase_t0 = 0;
hal::NetStatus st{hal::NetState::Idle, hal::NetError::None, 0, 0};
char want_ssid[33], want_pass[64];

volatile bool ntp_got = false;
volatile uint32_t ntp_sec = 0;

hal::NetAp aps[MAX_APS];
int ap_count = 0;

bool ensure_init() {
  if (inited) return true;
  if (init_failed) return false;
  if (!psram::size()) {
    init_failed = true;
    return false;
  }
  g_lwip_heap = psram::alloc(MEM_SIZE + 64);
  watchdog_update();
  if (!g_lwip_heap || cyw43_arch_init_with_country(CYW43_COUNTRY_UK) != 0) {
    init_failed = true;
    return false;
  }
  watchdog_update();
  cyw43_arch_enable_sta_mode();
  inited = true;
  return true;
}

void finish(hal::NetState s, hal::NetError e) {
  if (phase == Phase::Ntp) {
    cyw43_arch_lwip_begin();
    sntp_stop();
    cyw43_arch_lwip_end();
  }
  if (phase == Phase::Join || phase == Phase::Ntp) cyw43_wifi_leave(&cyw43_state, CYW43_ITF_STA);
  phase = Phase::Off;
  st.state = s;
  st.error = e;
  st.ip = 0;
}

int scan_cb(void *, const cyw43_ev_scan_result_t *r) {
  if (!r || r->ssid_len == 0 || r->ssid_len > 32) return 0;
  char name[33];
  memcpy(name, r->ssid, r->ssid_len);
  name[r->ssid_len] = 0;
  for (int i = 0; i < ap_count; i++) {
    if (!strcmp(aps[i].ssid, name)) {
      if (r->rssi > aps[i].rssi) aps[i].rssi = (int8_t)r->rssi;
      return 0;
    }
  }
  if (ap_count < MAX_APS) {
    hal::NetAp &a = aps[ap_count++];
    strcpy(a.ssid, name);
    a.rssi = (int8_t)r->rssi;
    a.secure = r->auth_mode != 0;
  }
  return 0;
}

}  // namespace

extern "C" void tbp_sntp_set_time(unsigned int sec) {
  ntp_sec = sec;
  ntp_got = true;
}

namespace hal {

bool net_available() { return psram::size() && !init_failed; }

void net_sync(const char *ssid, const char *password) {
  if (phase != Phase::Off) finish(NetState::Idle, NetError::None);
  if (!ensure_init()) {
    st.state = NetState::Failed;
    st.error = NetError::NoHardware;
    return;
  }
  strncpy(want_ssid, ssid, sizeof want_ssid - 1);
  want_ssid[sizeof want_ssid - 1] = 0;
  strncpy(want_pass, password ? password : "", sizeof want_pass - 1);
  want_pass[sizeof want_pass - 1] = 0;
  if (!want_ssid[0]) {
    st.state = NetState::Failed;
    st.error = NetError::NoNetwork;
    return;
  }
  int err = cyw43_arch_wifi_connect_async(want_ssid, want_pass[0] ? want_pass : nullptr,
                                          want_pass[0] ? CYW43_AUTH_WPA2_MIXED_PSK : CYW43_AUTH_OPEN);
  if (err) {
    st.state = NetState::Failed;
    st.error = NetError::JoinFailed;
    return;
  }
  phase = Phase::Join;
  phase_t0 = millis();
  st.state = NetState::Joining;
  st.error = NetError::None;
}

void net_scan() {
  if (phase != Phase::Off) return;
  if (!ensure_init()) {
    st.state = NetState::Failed;
    st.error = NetError::NoHardware;
    return;
  }
  ap_count = 0;
  cyw43_wifi_scan_options_t opts = {};
  if (cyw43_wifi_scan(&cyw43_state, &opts, nullptr, scan_cb) == 0) {
    phase = Phase::Scan;
    phase_t0 = millis();
    st.state = NetState::Scanning;
  }
}

int net_scan_results(NetAp *out, int max) {
  // strongest first
  int idx[MAX_APS];
  for (int i = 0; i < ap_count; i++) idx[i] = i;
  for (int i = 1; i < ap_count; i++)
    for (int j = i; j > 0 && aps[idx[j]].rssi > aps[idx[j - 1]].rssi; j--) {
      int t = idx[j]; idx[j] = idx[j - 1]; idx[j - 1] = t;
    }
  int n = ap_count < max ? ap_count : max;
  for (int i = 0; i < n; i++) out[i] = aps[idx[i]];
  return n;
}

void net_cancel() {
  if (phase == Phase::Scan) {
    phase = Phase::Off;  // the driver finishes the scan on its own
    st.state = NetState::Idle;
    return;
  }
  if (phase != Phase::Off) finish(NetState::Idle, NetError::None);
}

void net_poll() {
  if (!inited) return;
  cyw43_arch_poll();
  uint32_t t = millis() - phase_t0;

  switch (phase) {
    case Phase::Join: {
      int ls = cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA);
      if (ls == CYW43_LINK_UP) {
        st.ip = cyw43_state.netif[CYW43_ITF_STA].ip_addr.addr;
        ntp_got = false;
        cyw43_arch_lwip_begin();
        sntp_setoperatingmode(SNTP_OPMODE_POLL);
        sntp_setservername(0, "pool.ntp.org");
        sntp_setservername(1, "time.google.com");
        sntp_init();
        cyw43_arch_lwip_end();
        phase = Phase::Ntp;
        phase_t0 = millis();
        st.state = NetState::Querying;
      } else if (ls == CYW43_LINK_BADAUTH) {
        finish(NetState::Failed, NetError::BadPassword);
      } else if (ls == CYW43_LINK_NONET) {
        finish(NetState::Failed, NetError::NoNetwork);
      } else if (ls == CYW43_LINK_FAIL) {
        finish(NetState::Failed, NetError::JoinFailed);
      } else if (t > JOIN_TIMEOUT_MS) {
        finish(NetState::Failed, ls == CYW43_LINK_NOIP ? NetError::NoAddress : NetError::JoinFailed);
      }
      break;
    }
    case Phase::Ntp:
      if (ntp_got) {
        clock_set_utc((int64_t)ntp_sec);
        st.synced_utc = (int64_t)ntp_sec;
        finish(NetState::Synced, NetError::None);
      } else if (t > NTP_TIMEOUT_MS) {
        finish(NetState::Failed, NetError::NoTime);
      }
      break;
    case Phase::Scan:
      if (!cyw43_wifi_scan_active(&cyw43_state) || t > 10000) {
        phase = Phase::Off;
        st.state = NetState::Idle;
      }
      break;
    default:
      break;
  }
}

NetStatus net_status() { return st; }

}  // namespace hal
