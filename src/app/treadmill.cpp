#include "app/treadmill.h"

#include "app/store.h"

Treadmill g_treadmill;

void Treadmill::push(hal::RfCode c) {
  if (qlen_ >= QMAX) return;
  q_[(qhead_ + qlen_) % QMAX] = c;
  qlen_++;
}

void Treadmill::start() {
  qlen_ = 0;
  push(hal::RfCode::Start);
  state_ = STARTING;
  start_sent_ = false;
  speed_ = 0;
}

void Treadmill::stop() {
  qlen_ = 0;
  push(hal::RfCode::Stop);  // always resend: speed is open-loop, a missed STOP must not leave the belt running
  state_ = STOPPED;
  speed_ = 0;
  target_ = 0;
}

void Treadmill::raw(hal::RfCode code) { push(code); }

void Treadmill::set_target(int dk) {
  const Settings &s = g_settings;
  if (dk < s.min_dk) dk = s.min_dk;
  if (dk > s.max_dk) dk = s.max_dk;
  target_ = dk;
  if (state_ == READY) plan_presses();
}

void Treadmill::plan_presses() {
  // Replace any queued speed presses with a fresh plan from the current speed
  qlen_ = 0;
  int tap = g_settings.tap_dk ? g_settings.tap_dk : 1;
  int delta = target_ - speed_;
  int n = (delta >= 0 ? delta + tap / 2 : -delta + tap / 2) / tap;
  for (int i = 0; i < n; i++) push(delta > 0 ? hal::RfCode::SpeedUp : hal::RfCode::SpeedDown);
}

int Treadmill::start_remaining_ms(uint32_t now) const {
  if (state_ != STARTING) return 0;
  if (!start_sent_) return g_settings.start_delay_s * 1000;
  return (int)(ready_at_ - now) > 0 ? (int)(ready_at_ - now) : 0;
}

void Treadmill::tick(uint32_t now) {
  const Settings &s = g_settings;
  if (sending_) {
    if (hal::rf_busy()) return;
    sending_ = false;
    next_ok_ = now + s.gap_ms;
    if (sending_code_ == hal::RfCode::Start && state_ == STARTING) {
      start_sent_ = true;
      ready_at_ = now + s.start_delay_s * 1000u;
    }
  }

  if (state_ == STARTING && start_sent_ && (int32_t)(now - ready_at_) >= 0) {
    state_ = READY;
    speed_ = s.start_dk;
    if (target_ < s.min_dk) target_ = s.min_dk;
    plan_presses();
  }

  if (qlen_ == 0 || (int32_t)(now - next_ok_) < 0) return;
  hal::RfCode c = q_[qhead_];
  if (!hal::rf_send(c, s.rf_repeats)) return;
  qhead_ = (qhead_ + 1) % QMAX;
  qlen_--;
  sending_ = true;
  sending_code_ = c;
  presses_++;
  int tap = s.tap_dk ? s.tap_dk : 1;
  if (state_ == READY) {
    if (c == hal::RfCode::SpeedUp) speed_ += tap;
    if (c == hal::RfCode::SpeedDown && speed_ > tap) speed_ -= tap;
  }
}
