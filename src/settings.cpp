#include "settings.h"

#include <ArduinoJson.h>
#include <Preferences.h>
#include <esp_ota_ops.h>
#include "config.h"
#include "secrets.h"

static Settings deviceSettings;

Settings &settings() { return deviceSettings; }

static void copyText(char *destination, size_t destinationSize, const char *source) {
    strlcpy(destination, source ? source : "", destinationSize);
}

const OtpEntry &Settings::otp(size_t index) const {
    const StoredOtpEntry &stored = otpEntries[index];
    otpViews[index] = OtpEntry(stored.name, stored.secret, stored.digits,
                               stored.periodSeconds, stored.algorithm);
    return otpViews[index];
}

const StaticPinEntry &Settings::staticPin(size_t index) const {
    const StoredStaticPinEntry &stored = staticPinEntries[index];
    staticPinViews[index] =
        StaticPinEntry(stored.name, stored.value, stored.showInPreview);
    return staticPinViews[index];
}

void Settings::resetToDefaults() {
    memset(otpEntries, 0, sizeof(otpEntries));
    memset(staticPinEntries, 0, sizeof(staticPinEntries));
    memset(wifiCredentials, 0, sizeof(wifiCredentials));
    otpEntryCount = min((size_t)OTP_ENTRY_COUNT, MAX_OTP_ENTRIES);
    staticPinEntryCount = min((size_t)STATIC_PIN_ENTRY_COUNT, MAX_STATIC_PIN_ENTRIES);
    wifiCredentialCount = min((size_t)WIFI_CREDENTIAL_COUNT, MAX_WIFI_CREDENTIALS);
    for (size_t i = 0; i < otpEntryCount; ++i) {
        copyText(otpEntries[i].name, sizeof(otpEntries[i].name), OTP_ENTRIES[i].name);
        copyText(otpEntries[i].secret, sizeof(otpEntries[i].secret), OTP_ENTRIES[i].base32Secret);
        otpEntries[i].digits = OTP_ENTRIES[i].digits;
        otpEntries[i].periodSeconds = OTP_ENTRIES[i].periodSeconds;
        otpEntries[i].algorithm = OTP_ENTRIES[i].algorithm;
    }
    for (size_t i = 0; i < staticPinEntryCount; ++i) {
        copyText(staticPinEntries[i].name, sizeof(staticPinEntries[i].name), STATIC_PIN_ENTRIES[i].name);
        copyText(staticPinEntries[i].value, sizeof(staticPinEntries[i].value), STATIC_PIN_ENTRIES[i].value);
        staticPinEntries[i].showInPreview = STATIC_PIN_ENTRIES[i].showInPreview;
    }
    for (size_t i = 0; i < wifiCredentialCount; ++i) {
        copyText(wifiCredentials[i].ssid, sizeof(wifiCredentials[i].ssid), WIFI_CREDENTIALS[i].ssid);
        copyText(wifiCredentials[i].password, sizeof(wifiCredentials[i].password), WIFI_CREDENTIALS[i].password);
    }
    copyText(lockPin, sizeof(lockPin), LOCK_PASSCODE);
    copyText(timezonePosix, sizeof(timezonePosix), TZ_POSIX);
    for (size_t i = 0; i < MAX_NTP_SERVERS; ++i) {
        copyText(ntpServers[i], sizeof(ntpServers[i]), i < NTP_SERVER_COUNT ? NTP_SERVERS[i] : "");
    }
    brightnessPercent = LCD_BRIGHTNESS_PERCENT;
    flip180 = LCD_FLIP_180;
    serialDebug = ENABLE_SERIAL_DEBUG;
    sendEnterAfterOtp = false;
}

void Settings::begin() {
    char firmwareId[65];
    esp_ota_get_app_elf_sha256(firmwareId, sizeof(firmwareId));

    Preferences preferences;
    preferences.begin("2fa-config", false);
    String json = preferences.getString("settings", "");
    // A newly flashed build makes secrets.h/config.h authoritative again.
    bool newFirmware = preferences.getString("firmware", "") != firmwareId;
    if (newFirmware) {
        preferences.putString("firmware", firmwareId);
    }
    preferences.end();

    String error;
    if (newFirmware || json.length() == 0 || !importJson(json, error)) {
        resetToDefaults();
        save();
    }
}

bool Settings::save() {
    Preferences preferences;
    preferences.begin("2fa-config", false);
    bool saved = preferences.putString("settings", exportJson()) > 0;
    preferences.end();
    return saved;
}

String Settings::exportJson() const {
    JsonDocument document;
    document["version"] = 1;
    document["lockPin"] = lockPin;
    document["brightness"] = brightnessPercent;
    document["flip180"] = flip180;
    document["serialDebug"] = serialDebug;
    document["sendEnterAfterOtp"] = sendEnterAfterOtp;
    document["timezone"] = timezonePosix;
    JsonArray ntp = document["ntpServers"].to<JsonArray>();
    for (const auto &server : ntpServers) ntp.add(server);
    JsonArray wifi = document["wifi"].to<JsonArray>();
    for (size_t i = 0; i < wifiCredentialCount; ++i) {
        JsonObject item = wifi.add<JsonObject>();
        item["ssid"] = wifiCredentials[i].ssid;
        item["password"] = wifiCredentials[i].password;
    }
    JsonArray otp = document["otps"].to<JsonArray>();
    for (size_t i = 0; i < otpEntryCount; ++i) {
        JsonObject item = otp.add<JsonObject>();
        item["name"] = otpEntries[i].name;
        item["secret"] = otpEntries[i].secret;
        item["digits"] = otpEntries[i].digits;
        item["period"] = otpEntries[i].periodSeconds;
        item["algorithm"] = otpEntries[i].algorithm;
    }
    JsonArray pins = document["staticPins"].to<JsonArray>();
    for (size_t i = 0; i < staticPinEntryCount; ++i) {
        JsonObject item = pins.add<JsonObject>();
        item["name"] = staticPinEntries[i].name;
        item["value"] = staticPinEntries[i].value;
        item["showInPreview"] = staticPinEntries[i].showInPreview;
    }
    String output;
    serializeJson(document, output);
    return output;
}

bool Settings::importJson(const String &json, String &error) {
    JsonDocument document;
    DeserializationError result = deserializeJson(document, json);
    if (result) { error = "Invalid JSON"; return false; }
    if (!document["version"].is<int>()) { error = "Unsupported backup"; return false; }
    JsonArrayConst otps = document["otps"].as<JsonArrayConst>();
    JsonArrayConst pins = document["staticPins"].as<JsonArrayConst>();
    JsonArrayConst wifi = document["wifi"].as<JsonArrayConst>();
    if (otps.size() > MAX_OTP_ENTRIES || pins.size() > MAX_STATIC_PIN_ENTRIES || wifi.size() > MAX_WIFI_CREDENTIALS) { error = "Too many entries"; return false; }
    resetToDefaults();
    otpEntryCount = otps.size(); staticPinEntryCount = pins.size(); wifiCredentialCount = wifi.size();
    for (size_t i = 0; i < otpEntryCount; ++i) {
        JsonObjectConst item = otps[i];
        copyText(otpEntries[i].name, sizeof(otpEntries[i].name), item["name"] | "");
        copyText(otpEntries[i].secret, sizeof(otpEntries[i].secret), item["secret"] | "");
        otpEntries[i].digits = item["digits"] | 6;
        otpEntries[i].periodSeconds = item["period"] | 30;
        otpEntries[i].algorithm = (OtpAlgorithm)(item["algorithm"] | 0);
        if (!otpEntries[i].name[0] || !otpEntries[i].secret[0] || otpEntries[i].digits == 0 || otpEntries[i].digits > 8 || otpEntries[i].periodSeconds == 0) { error = "Invalid OTP entry"; return false; }
    }
    for (size_t i = 0; i < staticPinEntryCount; ++i) {
        JsonObjectConst item = pins[i];
        copyText(staticPinEntries[i].name, sizeof(staticPinEntries[i].name), item["name"] | "");
        copyText(staticPinEntries[i].value, sizeof(staticPinEntries[i].value), item["value"] | "");
        staticPinEntries[i].showInPreview = item["showInPreview"] | true;
        if (!staticPinEntries[i].name[0] || !staticPinEntries[i].value[0]) { error = "Invalid static PIN"; return false; }
    }
    for (size_t i = 0; i < wifiCredentialCount; ++i) {
        JsonObjectConst item = wifi[i];
        copyText(wifiCredentials[i].ssid, sizeof(wifiCredentials[i].ssid), item["ssid"] | "");
        copyText(wifiCredentials[i].password, sizeof(wifiCredentials[i].password), item["password"] | "");
        if (!wifiCredentials[i].ssid[0]) { error = "Invalid Wi-Fi entry"; return false; }
    }
    copyText(lockPin, sizeof(lockPin), document["lockPin"] | "");
    copyText(timezonePosix, sizeof(timezonePosix), document["timezone"] | "UTC0");
    JsonArrayConst ntp = document["ntpServers"].as<JsonArrayConst>();
    for (size_t i = 0; i < MAX_NTP_SERVERS; ++i) copyText(ntpServers[i], sizeof(ntpServers[i]), i < ntp.size() ? ntp[i] | "" : "");
    brightnessPercent = (uint8_t)min(100, document["brightness"] | 80);
    if (document["flip180"].is<bool>()) {
        flip180 = document["flip180"];
    } else {
        // Older backups stored a raw rotation; 1 and 7 were the unflipped ones.
        int legacyRotation = document["rotation"] | LCD_ROTATION_FLIPPED;
        flip180 = legacyRotation != 1 && legacyRotation != 7;
    }
    serialDebug = document["serialDebug"] | true;
    sendEnterAfterOtp = document["sendEnterAfterOtp"] | false;
    return true;
}
