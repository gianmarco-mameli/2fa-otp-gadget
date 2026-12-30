#pragma once
#include <Arduino.h>

// Maintains the UTC system clock used by TOTP.
class TimeSync {
   public:
    // Sets the display timezone and restores the e-paper RTC if valid.
    bool begin();
    // Blocking, up to ~15s. Returns true on success.
    // Requires Wi-Fi; poll services hardware controls while waiting.
    bool syncNow(void (*poll)() = nullptr);
    bool isSynced() const { return synced; }
    // True if the most recent syncNow() call failed.
    bool lastSyncFailed() const { return failed; }

   private:
    bool synced = false;
    bool failed = false;
};
