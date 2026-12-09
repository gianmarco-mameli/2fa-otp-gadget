#include "time_sync.h"
#include <time.h>
#include "config.h"
#include "settings.h"

// Anything before ~2021 means the clock hasn't been set yet.
static const time_t MIN_VALID_EPOCH = 1609459200;

bool TimeSync::syncNow() {
    // configTzTime sets the TZ env var from a POSIX TZ string (e.g.
    // "CET-1CEST,M3.5.0,M10.5.0/3"), so DST start/end are applied
    // automatically forever - no manual seasonal adjustment needed. TOTP
    // itself uses time(nullptr), the raw UTC epoch, so it's unaffected by
    // timezone either way; this only affects the clock shown on screen.
    configTzTime(settings().timezone(), settings().ntpServer(0),
                 settings().ntpServer(1), settings().ntpServer(2));

    Serial.println("[Time] Waiting for NTP sync...");
    time_t now = time(nullptr);
    unsigned long start = millis();
    while (now < MIN_VALID_EPOCH && millis() - start < 15000) {
        delay(250);
        now = time(nullptr);
    }

    if (now >= MIN_VALID_EPOCH) {
        synced = true;
        failed = false;
        Serial.printf("[Time] Synced, unix time = %ld\n", (long)now);
        return true;
    }

    failed = true;
    Serial.println("[Time] Sync failed/timed out");
    return false;
}
