#include "battery.h"
#include "battery_voltage.h"

#include <WiFi.h>
#include "config.h"

int batteryPercent() {
#if ENABLE_BATTERY
    static int percent = -1;
    static unsigned long lastSample = 0;
    static bool sampled = false;
    if (WiFi.getMode() != WIFI_OFF) {
        return percent;
    }
    if (!sampled || millis() - lastSample >= BATTERY_SAMPLE_INTERVAL_MS) {
        sampled = true;
        lastSample = millis();
        analogSetPinAttenuation(BATTERY_ADC_PIN, ADC_11db);
        uint32_t millivolts = analogReadMilliVolts(BATTERY_ADC_PIN) *
                              BATTERY_DIVIDER_NUMERATOR /
                              BATTERY_DIVIDER_DENOMINATOR;
        percent = batteryPercentFromMillivolts(millivolts);
    }
    return percent;
#else
    return -1;
#endif
}
