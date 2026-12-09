#pragma once
#include <Arduino.h>

// Synchronizes the system clock over NTP (UTC), which TOTP depends on.
// Assumes Wi-Fi is already connected when syncNow() is called.
class TimeSync {
   public:
    // Blocking, up to ~15s. Returns true on success.
    bool syncNow();
    bool isSynced() const { return synced; }
    // True if the most recent syncNow() call failed.
    bool lastSyncFailed() const { return failed; }

   private:
    bool synced = false;
    bool failed = false;
};
