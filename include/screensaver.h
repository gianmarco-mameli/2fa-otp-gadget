#pragma once
#include <Arduino_GFX_Library.h>

// Shared "bouncing clock" screensaver (DVD-logo style), used by both the
// lock screen and the main OTP UI to avoid burning in static content on the
// LCD after long periods of inactivity.
class Screensaver {
   public:
    // Call once when the screensaver activates, to pick a random start
    // position/direction.
    void reset(Arduino_GFX *gfx);

    // Call once per tick (~1/sec is plenty); moves, bounces off the edges,
    // and redraws HH:MM (or "--:--" if time isn't synced yet).
    void draw(Arduino_GFX *gfx, bool timeSynced);

   private:
    int16_t x = 0, y = 0, vx = 0, vy = 0;
};
