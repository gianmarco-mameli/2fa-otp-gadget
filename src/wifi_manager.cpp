#include "wifi_manager.h"
#include <WiFi.h>
#include "config.h"
#include "settings.h"

static bool tryNetwork(const StoredWifiCredential &network, void (*poll)()) {
    Serial.printf("[WiFi] Trying %s...\n", network.ssid);
    // Hidden SSIDs work because begin() probes for the SSID directly.
    WiFi.begin(network.ssid, network.password[0] ? network.password : nullptr);

    unsigned long start = millis();
    while (millis() - start < WIFI_CONNECT_TIMEOUT_MS) {
        if (poll) poll();
        wl_status_t status = WiFi.status();
        if (status == WL_CONNECTED) {
            return true;
        }
        delay(100);
    }
    Serial.printf("[WiFi] %s: timed out after %lu ms (status=%d)\n",
                  network.ssid, (unsigned long)(millis() - start),
                  (int)WiFi.status());
    WiFi.disconnect(false, true);
    delay(100);
    return false;
}

static bool canResolveNtpServers(void (*poll)()) {
    bool anyConfigured = false;
    for (size_t i = 0; i < MAX_NTP_SERVERS; ++i) {
        if (poll) poll();
        const char *host = settings().ntpServer(i);
        if (!host[0]) {
            continue;
        }
        anyConfigured = true;
        IPAddress ip;
        if (WiFi.hostByName(host, ip) == 1) {
            Serial.printf("[WiFi] Resolved %s -> %s\n", host, ip.toString().c_str());
            return true;
        }
        Serial.printf("[WiFi] Could not resolve %s\n", host);
    }
    return !anyConfigured;
}

bool WifiManager::connectNow(NoInternetPrompt prompt, void (*poll)()) {
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    // Default rejects anything below WPA2; accept WPA/WPA2-mixed routers too.
    WiFi.setMinSecurity(WIFI_AUTH_WPA_PSK);
    // Pick the strongest AP when several share an SSID (mesh/extenders).
    WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);

    size_t count = settings().wifiCount();
    for (size_t i = 0; i < count; ++i) {
        const StoredWifiCredential &network = settings().wifi(i);
        while (tryNetwork(network, poll)) {
            if (canResolveNtpServers(poll)) {
                failed = false;
                Serial.printf("[WiFi] Connected to %s (%s)\n", WiFi.SSID().c_str(),
                              WiFi.localIP().toString().c_str());
                return true;
            }
            Serial.printf("[WiFi] %s: connected but no internet\n", network.ssid);
            NoInternetChoice choice = prompt ? prompt(network.ssid, i + 1 == count)
                                             : NoInternetChoice::Next;
            WiFi.disconnect(false, true);
            delay(100);
            if (choice == NoInternetChoice::Next) {
                break;
            }
        }
    }
    failed = true;
    Serial.println("[WiFi] Connect failed");
    return false;
}

void WifiManager::disconnect() {
    WiFi.disconnect(true, true);
    WiFi.mode(WIFI_OFF);
    Serial.println("[WiFi] Disconnected, radio off");
}

bool WifiManager::isConnected() const {
    return WiFi.status() == WL_CONNECTED;
}
