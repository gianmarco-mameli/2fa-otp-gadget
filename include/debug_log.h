#pragma once

#include "config.h"
#include <Arduino.h>
#include <stdarg.h>

// Lightweight non-blocking debug wrappers. Output is controlled by the saved
// serial-debug setting and is dropped when the TX buffer has insufficient
// space, so logging never blocks the main loop.

void dbgPrint(const char *msg);
void dbgPrintf(const char *fmt, ...);
