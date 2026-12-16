// Open-loop treadmill control over the 433MHz remote link.
//
// The treadmill gives no feedback, so - like the original firmware - we track
// an *assumed* belt speed by counting the presses we send. Presses are queued
// and sent one at a time (each takes ~200ms on air plus a gap), so the UI never
// blocks while the belt ramps.
#pragma once
#include <stdint.h>
#include "hal.h"

class Treadmill {
 public:
  void tick(uint32_t now);
  void start();                 // START, then wait out the belt's own countdown
  void stop();                  // STOP, forget pending presses
  void set_target(int dk);      // queue presses to reach this speed
  void raw(hal::RfCode code);   // single press for testing the link

  int speed() const { return speed_; }      // assumed belt speed (0.1 km/h)
  int target() const { return target_; }
  bool moving() const { return state_ == READY; }
  bool starting() const { return state_ == STARTING; }
  bool adjusting() const { return qlen_ > 0 || sending_; }
  int start_remaining_ms(uint32_t now) const;
  uint32_t presses_sent() const { return presses_; }

 private:
  enum State : uint8_t { STOPPED, STARTING, READY };
  void push(hal::RfCode c);
  void plan_presses();

  static constexpr int QMAX = 128;
  hal::RfCode q_[QMAX];
  int qhead_ = 0, qlen_ = 0;
  bool sending_ = false;
  hal::RfCode sending_code_ = hal::RfCode::Stop;
  uint32_t next_ok_ = 0;
  State state_ = STOPPED;
  bool start_sent_ = false;
  uint32_t ready_at_ = 0;
  int speed_ = 0;
  int target_ = 0;
  uint32_t presses_ = 0;
};

extern Treadmill g_treadmill;
