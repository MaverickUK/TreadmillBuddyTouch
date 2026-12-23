#include "app/netsync.h"

#include <stdio.h>

#include "app/app.h"
#include "app/clock.h"
#include "app/dates.h"
#include "app/screens.h"
#include "app/session.h"
#include "app/store.h"

namespace {

constexpr uint32_t DAY_MS = 24u * 60 * 60 * 1000;
constexpr uint32_t RETRY_MS = 60u * 60 * 1000;        // after a failure, with the clock set
constexpr uint32_t RETRY_NO_CLOCK_MS = 2u * 60 * 1000; // after a failure, clock unknown

bool user_started = false;
bool due_set = false;
uint32_t next_due = 0;
uint32_t attempts = 0;
hal::NetState last_state = hal::NetState::Idle;
char line[64];

}  // namespace

bool netsync_configured() { return g_settings.wifi_sync && g_settings.wifi_ssid[0]; }

bool netsync_busy() {
  hal::NetState s = hal::net_status().state;
  return s == hal::NetState::Joining || s == hal::NetState::Querying;
}

void netsync_start(bool user) {
  if (!g_settings.wifi_ssid[0]) return;
  user_started = user;
  attempts++;
  hal::net_sync(g_settings.wifi_ssid, g_settings.wifi_pass);
}

void netsync_init() {
  if (netsync_configured()) netsync_start(false);
}

uint32_t netsync_attempts() { return attempts; }

void netsync_frame(uint32_t now) {
  hal::net_poll();
  hal::NetStatus st = hal::net_status();

  if (st.state != last_state) {
    if (st.state == hal::NetState::Synced) {
      g_settings.last_epoch = (uint32_t)local_now();
      settings_touch();
      next_due = now + DAY_MS;
      due_set = true;
      if (app_screen() == Screen::ClockSet) {
        app_go(Screen::Home);
        app_toast("Clock set from the internet");
      } else if (user_started) {
        app_toast("Clock synced");
      }
      user_started = false;
    } else if (st.state == hal::NetState::Failed) {
      next_due = now + (hal::clock_valid() ? RETRY_MS : RETRY_NO_CLOCK_MS);
      due_set = true;
      if (user_started) app_toast(net_error_text(st.error));
      user_started = false;
    }
    last_state = st.state;
  }

  // Daily re-sync, and retries. Not mid-walk: the radio coming up costs a moment.
  bool walking = g_session.state == SessionState::Starting || g_session.state == SessionState::Running ||
                 g_session.state == SessionState::Paused;
  if (due_set && (int32_t)(now - next_due) >= 0 && netsync_configured() && !walking &&
      (st.state == hal::NetState::Idle || st.state == hal::NetState::Synced || st.state == hal::NetState::Failed)) {
    due_set = false;
    netsync_start(false);
  }
}

const char *net_error_text(hal::NetError e) {
  switch (e) {
    case hal::NetError::NoHardware: return "Wi-Fi isn't available";
    case hal::NetError::NoNetwork: return "Network not found";
    case hal::NetError::BadPassword: return "Wrong password";
    case hal::NetError::JoinFailed: return "Couldn't join the network";
    case hal::NetError::NoAddress: return "No address from the router";
    case hal::NetError::NoTime: return "No reply from the time servers";
    default: return "Couldn't sync";
  }
}

const char *netsync_status_line() {
  hal::NetStatus st = hal::net_status();
  if (!g_settings.wifi_ssid[0]) return "Add a network to set the clock automatically";
  switch (st.state) {
    case hal::NetState::Joining:
      snprintf(line, sizeof line, "Connecting to %s…", g_settings.wifi_ssid);
      return line;
    case hal::NetState::Querying: return "Getting the time…";
    case hal::NetState::Scanning: return "Looking for networks…";
    case hal::NetState::Failed:
      snprintf(line, sizeof line, "Last try: %s", net_error_text(st.error));
      return line;
    default: break;
  }
  if (st.synced_utc) {
    int64_t local = local_from_utc(st.synced_utc);
    DateTime t = split_time(local);
    int32_t today_d = (int32_t)(local_now() / 86400);
    if (t.days == today_d) snprintf(line, sizeof line, "Synced today at %s", fmt_hm(t.hour, t.minute));
    else snprintf(line, sizeof line, "Synced %d %s at %s", t.day, month_short(t.month), fmt_hm(t.hour, t.minute));
    return line;
  }
  return g_settings.wifi_sync ? "Not synced yet" : "Automatic sync is off";
}
