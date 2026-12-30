#include "config.h"
#if BOARD_EPAPER
#include "rtc_clock.h"
#include <Arduino.h>
#include <Wire.h>

namespace {
constexpr uint8_t ADDRESS = 0x51;
constexpr uint8_t CONTROL = 0x00;
constexpr uint8_t RAM = 0x03;
constexpr uint8_t SECONDS = 0x04;
constexpr uint8_t VALID_MARKER = 0xA7;
constexpr uint8_t STOP = 0x20;
constexpr uint8_t HOUR_12 = 0x02;
constexpr uint8_t TEST_MODE = 0x80;
constexpr time_t MIN_EPOCH = 1609459200;

bool readRegisters(uint8_t reg, uint8_t *data, uint8_t length) {
    Wire.beginTransmission(ADDRESS);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom(ADDRESS, length) != length) {
        while (Wire.available()) Wire.read();
        return false;
    }
    for (uint8_t i = 0; i < length; ++i) data[i] = Wire.read();
    return true;
}

bool writeRegisters(uint8_t reg, const uint8_t *data, uint8_t length) {
    Wire.beginTransmission(ADDRESS);
    bool queued = Wire.write(reg) == 1 && Wire.write(data, length) == length;
    return Wire.endTransmission() == 0 && queued;
}

bool decodeBcd(uint8_t value, uint8_t mask, int &decoded) {
    value &= mask;
    if ((value & 0x0f) > 9 || (value >> 4) > 9) return false;
    decoded = (value >> 4) * 10 + (value & 0x0f);
    return true;
}

uint8_t bcd(int value) { return ((value / 10) << 4) | (value % 10); }
}

bool rtcReadUtc(time_t &epoch) {
    uint8_t registers[11];
    if (!readRegisters(CONTROL, registers, sizeof(registers))) {
        Serial.println("[RTC] I2C read failed");
        return false;
    }
    if ((registers[0] & (STOP | HOUR_12 | TEST_MODE)) ||
        registers[RAM] != VALID_MARKER || (registers[SECONDS] & 0x80)) {
        Serial.println("[RTC] Clock not initialized or oscillator stopped");
        return false;
    }

    int second, minute, hour, day, month, year;
    if (!decodeBcd(registers[4], 0x7f, second) ||
        !decodeBcd(registers[5], 0x7f, minute) ||
        !decodeBcd(registers[6], 0x3f, hour) ||
        !decodeBcd(registers[7], 0x3f, day) ||
        !decodeBcd(registers[9], 0x1f, month) ||
        !decodeBcd(registers[10], 0xff, year) ||
        second > 59 || minute > 59 || hour > 23 ||
        day < 1 || day > 31 || month < 1 || month > 12 ||
        registers[8] > 6) {
        Serial.println("[RTC] Invalid calendar data");
        return false;
    }
    static const uint8_t monthDays[] = {31, 28, 31, 30, 31, 30,
                                        31, 31, 30, 31, 30, 31};
    int fullYear = 2000 + year;
    bool leap = fullYear % 4 == 0;
    if (day > monthDays[month - 1] + (month == 2 && leap)) {
        Serial.println("[RTC] Invalid calendar date");
        return false;
    }
    // The RTC only represents 2000-2099, where every fourth year is leap.
    int days = 10957;  // 1970-01-01 to 2000-01-01
    for (int y = 2000; y < fullYear; ++y) days += 365 + (y % 4 == 0);
    for (int m = 1; m < month; ++m)
        days += monthDays[m - 1] + (m == 2 && leap);
    days += day - 1;
    time_t result = static_cast<time_t>(days) * 86400 + hour * 3600 +
                    minute * 60 + second;
    if (result < MIN_EPOCH) {
        Serial.println("[RTC] Calendar date predates valid time");
        return false;
    }
    epoch = result;
    return true;
}

bool rtcWriteUtc(time_t epoch) {
    tm utc;
    if (epoch < MIN_EPOCH || !gmtime_r(&epoch, &utc) ||
        utc.tm_year < 121 || utc.tm_year > 199) {
        Serial.println("[RTC] NTP time outside RTC range");
        return false;
    }
    uint8_t control;
    if (!readRegisters(CONTROL, &control, 1)) {
        Serial.println("[RTC] I2C read failed before update");
        return false;
    }
    const uint8_t invalid = 0;
    uint8_t stopped = (control & ~(HOUR_12 | TEST_MODE)) | STOP;
    uint8_t running = stopped & ~STOP;
    uint8_t date[] = {bcd(utc.tm_sec), bcd(utc.tm_min), bcd(utc.tm_hour),
                      bcd(utc.tm_mday), static_cast<uint8_t>(utc.tm_wday),
                      bcd(utc.tm_mon + 1), bcd(utc.tm_year % 100)};
    if (!writeRegisters(RAM, &invalid, 1) ||
        !writeRegisters(CONTROL, &stopped, 1) ||
        !writeRegisters(SECONDS, date, sizeof(date)) ||
        !writeRegisters(CONTROL, &running, 1)) {
        Serial.println("[RTC] I2C write failed; retained time invalidated");
        return false;
    }
    uint8_t seconds;
    if (!readRegisters(SECONDS, &seconds, 1) || (seconds & 0x80)) {
        Serial.println("[RTC] Oscillator not running after update");
        return false;
    }
    const uint8_t valid = VALID_MARKER;
    if (!writeRegisters(RAM, &valid, 1)) {
        Serial.println("[RTC] Failed to save validity marker");
        return false;
    }
    Serial.println("[RTC] UTC time saved");
    return true;
}
#endif
