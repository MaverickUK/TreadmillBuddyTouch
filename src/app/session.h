// A walk in progress: follows the programme, drives the treadmill, measures
// time/distance/energy, warns before speed changes and logs the result.
#pragma once
#include <stdint.h>
#include "app/programme.h"
#include "app/store.h"

enum class SessionState : uint8_t { None, Starting, Running, Paused, Done };

struct Session {
  SessionState state = SessionState::None;
  Programme plan;
  uint32_t start_epoch = 0;
  uint32_t elapsed_ms = 0;      // walking time on the plan clock
  float dist_m = 0;
  float kcal = 0;
  int seg = 0;
  uint8_t max_dk = 0;
  bool tweaked = false;         // speeds changed during the walk
  bool countdown = false;       // speed-change warning showing
  int countdown_next = -1;      // segment the warning is for
  int dismissed_next = -1;      // warning dismissed / applied early for this segment
  uint32_t paused_at = 0;
  uint32_t last_ckpt = 0;
  bool resuming = false;
  SessionRecord result{};       // filled when Done
  bool logged = false;          // result was written to the log (>= 30 s walked)

  int remaining_s() const;
  int countdown_s() const;      // seconds until the next segment starts
  int current_target() const;
};

extern Session g_session;

void session_begin(const Programme &p);
void session_tick(uint32_t now, uint32_t dt_ms);
void session_pause();
void session_resume();
void session_end();             // finish early and save
void session_nudge(int delta_dk);
// Change the planned speed of a segment still to come (the current one is nudged).
void session_set_segment_speed(int seg, int dk);
void session_keep_speed();      // "Stay at x" on the warning
void session_change_now();      // apply the next speed early
void session_recover_checkpoint();  // on boot: log a walk interrupted by power loss
