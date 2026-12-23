#include "app/clock.h"
#include "app/session.h"

#include <string.h>

#include "app/history.h"
#include "app/treadmill.h"
#include "hal.h"

Session g_session;

namespace {

void chime_warning() {
  if (!g_settings.chime) return;
  hal::tone(1760, 90);
  hal::tone(0, 60);
  hal::tone(1760, 90);
}

void chime_change() {
  if (g_settings.chime) hal::tone(2093, 140);
}

void chime_done() {
  if (!g_settings.chime) return;
  hal::tone(1568, 120);
  hal::tone(2093, 120);
  hal::tone(2637, 220);
}

void write_checkpoint(bool active) {
  Session &s = g_session;
  Checkpoint c{};
  c.start = s.start_epoch;
  c.elapsed_s = s.elapsed_ms / 1000;
  c.dist_m = (uint32_t)s.dist_m;
  c.kcal = (uint16_t)s.kcal;
  c.active = active;
  c.pattern = s.plan.pattern;
  c.max_dk = s.max_dk;
  strncpy(c.name, s.plan.name, sizeof c.name - 1);
  checkpoint_write(c);
}

void log_result(bool completed) {
  Session &s = g_session;
  SessionRecord &r = s.result;
  memset(&r, 0, sizeof r);
  r.start = s.start_epoch;
  uint32_t secs = s.elapsed_ms / 1000;
  r.dur_s = secs > 65535 ? 65535 : secs;
  r.dist_m = s.dist_m > 65535 ? 65535 : (uint16_t)s.dist_m;
  r.pattern = s.plan.pattern;
  r.avg_dk = secs ? (uint8_t)(s.dist_m / secs * 36.0f + 0.5f) : 0;
  r.max_dk = s.max_dk;
  r.flags = completed ? 1 : 0;
  r.kcal = (uint16_t)(s.kcal + 0.5f);
  strncpy(r.name, s.plan.name, sizeof r.name);
  s.logged = secs >= 30;
  if (s.logged) {
    log_append(r);
    history_add(r);
  }
  write_checkpoint(false);
}

void finish(bool completed) {
  g_treadmill.stop();
  log_result(completed);
  g_session.state = SessionState::Done;
  g_session.countdown = false;
  if (completed) chime_done();
  g_settings.last_epoch = (uint32_t)local_now();
  settings_touch();
}

}  // namespace

int Session::remaining_s() const {
  int total = plan.total_minutes() * 60;
  int r = total - (int)(elapsed_ms / 1000);
  return r < 0 ? 0 : r;
}

int Session::countdown_s() const {
  if (seg + 1 >= plan.count) return -1;
  int boundary = plan.start_minute(seg + 1) * 60;
  int r = boundary - (int)((elapsed_ms + 999) / 1000);
  return r < 0 ? 0 : r;
}

int Session::current_target() const { return g_treadmill.target(); }

void session_begin(const Programme &p) {
  Session &s = g_session;
  s = Session();
  s.plan = p;
  s.state = SessionState::Starting;
  s.start_epoch = (uint32_t)local_now();
  s.seg = 0;
  g_treadmill.start();
  g_treadmill.set_target(p.speed[0]);
  // remember as the last-used programme
  g_settings.last = p;
  g_settings.has_last = 1;
  settings_touch();
}

void session_pause() {
  Session &s = g_session;
  if (s.state != SessionState::Running && s.state != SessionState::Starting) return;
  g_treadmill.stop();
  s.state = SessionState::Paused;
  s.countdown = false;
  s.paused_at = hal::millis();
}

void session_resume() {
  Session &s = g_session;
  if (s.state != SessionState::Paused) return;
  s.state = SessionState::Starting;
  s.resuming = true;
  g_treadmill.start();
  int seg = s.plan.segment_at(s.elapsed_ms / 1000);
  if (seg < 0) seg = s.plan.count - 1;
  s.seg = seg;
  g_treadmill.set_target(s.plan.speed[seg]);
}

void session_end() {
  Session &s = g_session;
  if (s.state == SessionState::None || s.state == SessionState::Done) return;
  finish(false);
}

void session_nudge(int delta) {
  Session &s = g_session;
  if (s.state != SessionState::Running) return;
  int t = g_treadmill.target() + delta;
  g_treadmill.set_target(t);
  t = g_treadmill.target();  // clamped
  if (s.plan.speed[s.seg] != t) {
    s.plan.speed[s.seg] = t;
    s.plan.edited = 1;
    s.tweaked = true;
  }
}

void session_set_segment_speed(int i, int dk) {
  Session &s = g_session;
  if (s.state == SessionState::None || s.state == SessionState::Done) return;
  if (i <= s.seg || i >= s.plan.count) return;
  if (dk < g_settings.min_dk) dk = g_settings.min_dk;
  if (dk > g_settings.max_dk) dk = g_settings.max_dk;
  if (s.plan.speed[i] == dk) return;
  s.plan.speed[i] = (uint8_t)dk;
  s.plan.edited = 1;
  s.tweaked = true;
}

void session_keep_speed() {
  Session &s = g_session;
  if (!s.countdown || s.countdown_next < 0) return;
  s.plan.speed[s.countdown_next] = g_treadmill.target();
  s.plan.edited = 1;
  s.tweaked = true;
  s.dismissed_next = s.countdown_next;
  s.countdown = false;
}

void session_change_now() {
  Session &s = g_session;
  if (!s.countdown || s.countdown_next < 0) return;
  g_treadmill.set_target(s.plan.speed[s.countdown_next]);
  s.dismissed_next = s.countdown_next;
  s.countdown = false;
  chime_change();
}

void session_tick(uint32_t now, uint32_t dt) {
  Session &s = g_session;
  switch (s.state) {
    case SessionState::Starting:
      if (g_treadmill.moving()) {
        s.state = SessionState::Running;
        s.resuming = false;
      }
      break;
    case SessionState::Running: {
      s.elapsed_ms += dt;
      float kmh = g_treadmill.speed() * 0.1f;
      s.dist_m += kmh * dt / 3600.0f;
      // ACSM walking equation (level): VO2 = 0.1*speed(m/min) + 3.5 ml/kg/min, 5 kcal per litre O2
      float vo2 = 0.1f * (kmh * 1000.0f / 60.0f) + 3.5f;
      s.kcal += vo2 * g_settings.weight_kg / 1000.0f * 5.0f * (dt / 60000.0f);
      if (g_treadmill.speed() > s.max_dk) s.max_dk = g_treadmill.speed();

      int seg = s.plan.segment_at(s.elapsed_ms / 1000);
      if (seg < 0) {
        finish(true);
        break;
      }
      if (seg != s.seg) {
        s.seg = seg;
        s.countdown = false;
        if (g_treadmill.target() != s.plan.speed[seg]) {
          g_treadmill.set_target(s.plan.speed[seg]);
          chime_change();
        }
      }
      int next = seg + 1;
      if (next < s.plan.count && g_settings.countdown_s > 0 && s.dismissed_next != next &&
          s.plan.speed[next] != g_treadmill.target()) {
        int left = s.countdown_s();
        if (left <= g_settings.countdown_s && !s.countdown) {
          s.countdown = true;
          s.countdown_next = next;
          chime_warning();
        }
      } else if (s.countdown && (next >= s.plan.count || s.plan.speed[next] == g_treadmill.target())) {
        s.countdown = false;
      }
      break;
    }
    default:
      break;
  }

  if ((s.state == SessionState::Running || s.state == SessionState::Paused) && now - s.last_ckpt >= 60000) {
    s.last_ckpt = now;
    write_checkpoint(true);
  }
}

void session_recover_checkpoint() {
  Checkpoint c;
  if (!checkpoint_latest(c) || !c.active) return;
  if (c.elapsed_s >= 30) {
    SessionRecord r{};
    r.start = c.start;
    r.dur_s = c.elapsed_s > 65535 ? 65535 : c.elapsed_s;
    r.dist_m = c.dist_m > 65535 ? 65535 : c.dist_m;
    r.pattern = c.pattern;
    r.avg_dk = c.elapsed_s ? (uint8_t)((float)c.dist_m / c.elapsed_s * 36.0f + 0.5f) : 0;
    r.max_dk = c.max_dk;
    r.flags = 2;
    r.kcal = c.kcal;
    strncpy(r.name, c.name, sizeof r.name);
    log_append(r);
  }
  Checkpoint done = c;
  done.active = 0;
  checkpoint_write(done);
}
