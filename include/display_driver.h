#pragma once
#include <Arduino_GFX_Library.h>

// Creates and initializes the ST7789 display object, applying the pin
// mapping and offsets from config.h. Caller owns the returned pointer.
Arduino_GFX *displayInit();

// Commit a completed frame on buffered displays; a no-op on the LCD.
void displayPresent(bool force = false);

// Full white refresh and panel hibernation before removing e-paper power.
void displayPrepareShutdown();
