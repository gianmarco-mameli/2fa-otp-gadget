#include "battery_voltage.h"

int batteryPercentFromMillivolts(uint32_t millivolts) {
    if (millivolts < 2500 || millivolts > 4500) return -1;
    if (millivolts <= 3300) return 0;
    if (millivolts >= 4200) return 100;
    return (millivolts - 3300) * 100 / 900;
}
