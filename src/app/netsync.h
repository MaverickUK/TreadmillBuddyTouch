// When to set the clock over Wi-Fi, and how to describe what happened.
//
// Syncs at power-up, then once a day (never while a walk is under way). A sync
// the user asked for reports its result in a toast; background ones stay quiet
// unless they were what the clock screen was waiting for.
#pragma once
#include <stdint.h>
#include "hal.h"

bool netsync_configured();              // a network is saved and auto-sync is on
bool netsync_busy();                    // joining or asking for the time
void netsync_start(bool user);
void netsync_init();                    // call once after settings load
void netsync_frame(uint32_t now);
uint32_t netsync_attempts();            // syncs started since power-up
const char *net_error_text(hal::NetError e);
// "Synced 07:02 today", "Connecting to HomeNet…", "Couldn't sync: wrong password"
const char *netsync_status_line();
