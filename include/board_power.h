#pragma once
#include <Arduino_GFX_Library.h>

void boardPowerBegin();
// True on a short PWR press requesting a locked screensaver. A long press
// clears the display and powers off (deep sleep if USB supplies power).
bool boardPowerPoll(Arduino_GFX *gfx);
