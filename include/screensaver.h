#pragma once
#include <Arduino_GFX_Library.h>

// Shared clock screensaver with a new random position every minute.
class Screensaver {
   public:
    // Call once when the screensaver activates.
    void reset(Arduino_GFX *gfx);

    // Redraws HH:MM (or "--:--" if time isn't synced yet).
    void draw(Arduino_GFX *gfx, bool timeSynced);

   private:
    int16_t x = 0, y = 0;
    unsigned long lastPositionMs = 0;
    bool positionValid = false;
};
