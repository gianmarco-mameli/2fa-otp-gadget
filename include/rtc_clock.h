#pragma once
#include <time.h>

// PCF85063 on the e-paper V2, using the touch controller's initialized I2C bus.
bool rtcReadUtc(time_t &epoch);
bool rtcWriteUtc(time_t epoch);
