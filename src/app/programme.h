// Walking programmes: a list of segments, each a speed held for N minutes.
#pragma once
#include <stdint.h>

constexpr int MAX_SEGS = 40;

enum Pattern : uint8_t {
  PAT_WANDER,     // random walk - the original Treadmill Buddy plan
  PAT_HILLS,
  PAT_PYRAMID,
  PAT_INTERVALS,
  PAT_STEADY,
  PAT_RAMP,
  PAT_COUNT
};

// Speeds are stored in 0.1 km/h units ("dk"), durations in whole minutes.
struct Programme {
  char name[18];
  uint8_t pattern;
  uint8_t count;
  uint8_t speed[MAX_SEGS];
  uint8_t mins[MAX_SEGS];
  // generator parameters, so the editor's chips can regenerate the shape
  uint8_t total_min;
  uint8_t block_min;
  uint8_t lo, hi;
  uint16_t seed;
  uint8_t edited;  // segments were changed by hand since generation
  uint8_t _pad;

  int total_minutes() const;
  int start_minute(int seg) const;
  int segment_at(uint32_t elapsed_s) const;   // -1 once finished
  float est_km() const;
  int min_speed() const;
  int max_speed() const;
};

const char *pattern_name(uint8_t p);
const char *pattern_tag(uint8_t p);
void pattern_defaults(uint8_t p, int &total, int &block, int &lo, int &hi);

// (Re)builds the segment list from the programme's pattern and parameters.
void generate(Programme &p);
void make_programme(Programme &p, uint8_t pattern);

// Segment editing helpers (return false if not possible)
bool seg_split(Programme &p, int i);
bool seg_duplicate(Programme &p, int i);
bool seg_delete(Programme &p, int i);
