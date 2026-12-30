#pragma once
#include <Arduino_GFX_Library.h>
#include "touch_driver.h"
#include "screensaver.h"

// Optional PIN gate shown once at boot, before Wi-Fi/OTP UI start. Configure
// it in the web portal; leave it empty to disable. This is a deterrent against
// casual use if the device is lost, not hardware-backed security.
class LockScreen {
   public:
    // Blocks until the correct passcode is entered on the touchscreen.
    // Returns immediately if no passcode is configured. timeSynced controls
    // whether the idle screensaver shows the current time or --:--.
    // startWithScreensaver hides the keypad until the first wake touch.
    void requireUnlock(Arduino_GFX *gfx, TouchDriver *touch, bool timeSynced = false,
                       bool startWithScreensaver = false);

   private:
    struct Key {
        int16_t x, y, w, h;
        char label;
    };

    Arduino_GFX *gfx = nullptr;
    TouchDriver *touch = nullptr;
    Key keys[12];
    String entered;
    uint8_t failCount = 0;
    Screensaver screensaver;
    bool screensaverActive = false;

    void layoutKeys();
    void draw(const char *message);
    const Key *keyAt(int16_t x, int16_t y) const;
};
