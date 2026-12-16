// Captured OOK codes for the treadmill's own remote (JTX MoveLight), from the
// original Treadmill Buddy firmware (github.com/MaverickUK/TreadmillBuddy,
// rf_codes.py). Mark/space timings in microseconds, starting with a mark.
//
// These are specific to that treadmill. For another model, capture your
// remote's codes (e.g. with an RTL-SDR and rtl_433 -A, or a 433MHz receiver on
// a logic analyser) and replace the arrays below.
#pragma once
#include <stdint.h>

namespace rf_codes {

static const uint16_t LEAD_SYNC[] = {306, 9377};

static const uint16_t SPEED_UP[] = {
    356, 854, 352, 853, 353, 852, 352, 853, 352, 852, 352, 853, 352,
    853, 353, 856, 903, 350, 308, 850, 902, 351, 856, 349, 857, 350,
    855, 350, 856, 350, 855, 353, 858, 348, 309, 850, 903, 349, 309,
    849, 352, 854, 902, 350, 308, 850, 902, 347, 307, 9373,
};

static const uint16_t SPEED_DOWN[] = {
    356, 854, 352, 852, 352, 851, 352, 851, 352, 851, 352, 851, 353,
    851, 352, 856, 901, 351, 307, 849, 899, 352, 855, 349, 854, 350,
    854, 350, 854, 350, 853, 352, 856, 349, 307, 850, 900, 351, 308,
    848, 352, 851, 352, 853, 901, 350, 854, 347, 307, 9367,
};

static const uint16_t START[] = {
    355, 854, 352, 852, 352, 851, 353, 851, 352, 852, 352, 851, 353, 851,
    352, 856, 901, 351, 308, 849, 902, 350, 856, 350, 855, 350, 854, 350,
    854, 351, 855, 352, 856, 350, 307, 850, 902, 349, 308, 849, 352, 852,
    352, 852, 352, 853, 902, 347, 307, 9366,
};

static const uint16_t STOP[] = {
    352, 857, 349, 855, 349, 854, 350, 854, 349, 855, 349, 855, 349, 855,
    349, 859, 902, 348, 307, 852, 902, 348, 856, 350, 855, 350, 856, 350,
    856, 349, 858, 350, 857, 348, 308, 852, 899, 350, 307, 853, 349, 854,
    349, 855, 901, 349, 307, 848, 349, 9372,
};

}  // namespace rf_codes
