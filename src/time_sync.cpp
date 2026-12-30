#include "time_sync.h"
#include <stdlib.h>
#include <sys/time.h>
#include <time.h>
#include <esp_sntp.h>
#include "config.h"
#include "settings.h"
#if BOARD_EPAPER
#include "rtc_clock.h"
#endif

// Anything before ~2021 means the clock hasn't been set yet.
static const time_t MIN_VALID_EPOCH = 1609459200;

bool TimeSync::begin() {
    if (setenv("TZ", settings().timezone(), 1) != 0) {
        Serial.println("[Time] Failed to configure timezone");
    } else {
        tzset();
    }
#if BOARD_EPAPER
    time_t epoch;
    if (rtcReadUtc(epoch)) {
        timeval now = {epoch, 0};
        if (settimeofday(&now, nullptr) == 0) {
            synced = true;
            failed = false;
            Serial.printf("[Time] Restored RTC, unix time = %ld\n", (long)epoch);
            return true;
        }
        Serial.println("[Time] Failed to set system clock from RTC");
    }
    Serial.println("[Time] RTC unavailable; NTP required");
#endif
    return false;
}

bool TimeSync::syncNow(void (*poll)()) {
    // Consume a previous synchronization result; a valid system clock alone
    // does not prove that this NTP attempt has received a response.
    sntp_get_sync_status();
    configTzTime(settings().timezone(), settings().ntpServer(0),
                 settings().ntpServer(1), settings().ntpServer(2));

    Serial.println("[Time] Waiting for NTP sync...");
    unsigned long start = millis();
    while (millis() - start < 15000) {
        if (sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED) {
            time_t now = time(nullptr);
            if (now >= MIN_VALID_EPOCH) {
                synced = true;
                failed = false;
                Serial.printf("[Time] Synced, unix time = %ld\n", (long)now);
#if BOARD_EPAPER
                if (!rtcWriteUtc(now)) {
                    Serial.println("[Time] RTC update failed; time is valid only for this session");
                }
#endif
                return true;
            }
            Serial.println("[Time] NTP returned an invalid time");
            break;
        }
        if (poll) poll();
        delay(250);
    }

    failed = true;
    Serial.println("[Time] Sync failed/timed out");
    return false;
}
