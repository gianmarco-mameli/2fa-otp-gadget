#pragma once

#include <Arduino.h>
#include "config.h"
#include "secrets_types.h"

constexpr size_t MAX_OTP_ENTRIES = 12;
constexpr size_t MAX_STATIC_PIN_ENTRIES = 12;
constexpr size_t MAX_WIFI_CREDENTIALS = 8;
constexpr size_t MAX_NTP_SERVERS = 3;

struct StoredOtpEntry {
    char name[33];
    char secret[129];
    uint8_t digits;
    uint32_t periodSeconds;
    OtpAlgorithm algorithm;
};

struct StoredStaticPinEntry {
    char name[33];
    char value[65];
    bool showInPreview;
};

struct StoredWifiCredential {
    char ssid[33];
    char password[65];
};

class Settings {
   public:
    void begin();
    bool save();
    void resetToDefaults();

    size_t otpCount() const { return otpEntryCount; }
    size_t staticPinCount() const { return staticPinEntryCount; }
    size_t wifiCount() const { return wifiCredentialCount; }
    const OtpEntry &otp(size_t index) const;
    const StaticPinEntry &staticPin(size_t index) const;
    const StoredWifiCredential &wifi(size_t index) const { return wifiCredentials[index]; }

    const char *lockPasscode() const { return lockPin; }
    const char *timezone() const { return timezonePosix; }
    const char *ntpServer(size_t index) const { return index < MAX_NTP_SERVERS ? ntpServers[index] : ""; }
    uint8_t brightness() const { return brightnessPercent; }
    uint8_t rotation() const { return flip180 ? LCD_ROTATION_FLIPPED : LCD_ROTATION_NORMAL; }
    uint8_t touchRotation() const { return rotation(); }
    bool flipped180() const { return flip180; }
    bool serialDebugEnabled() const { return serialDebug; }
    bool sendEnterAfterOtpEnabled() const { return sendEnterAfterOtp; }

    bool importJson(const String &json, String &error);
    String exportJson() const;

   private:
    StoredOtpEntry otpEntries[MAX_OTP_ENTRIES]{};
    StoredStaticPinEntry staticPinEntries[MAX_STATIC_PIN_ENTRIES]{};
    StoredWifiCredential wifiCredentials[MAX_WIFI_CREDENTIALS]{};
    char lockPin[17]{};
    char timezonePosix[65]{};
    char ntpServers[MAX_NTP_SERVERS][65]{};
    uint8_t otpEntryCount = 0;
    uint8_t staticPinEntryCount = 0;
    uint8_t wifiCredentialCount = 0;
    uint8_t brightnessPercent = 80;
    bool flip180 = LCD_FLIP_180;
    bool serialDebug = true;
    bool sendEnterAfterOtp = false;

    mutable OtpEntry otpViews[MAX_OTP_ENTRIES];
    mutable StaticPinEntry staticPinViews[MAX_STATIC_PIN_ENTRIES];
};

Settings &settings();
