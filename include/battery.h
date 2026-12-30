#pragma once

#include <Arduino.h>

// Returns -1 if monitoring is disabled or no valid sample is available.
int batteryPercent();
