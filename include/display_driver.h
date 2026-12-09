#pragma once
#include <Arduino_GFX_Library.h>

// Creates and initializes the ST7789 display object, applying the pin
// mapping and offsets from config.h. Caller owns the returned pointer.
Arduino_GFX *displayInit();
