#pragma once
#include <Arduino.h>

enum class NoInternetChoice { Retry, Next };
// Asked when a network connects but its NTP servers can't be resolved.
using NoInternetPrompt = NoInternetChoice (*)(const char *ssid, bool lastNetwork);

// Connects to Wi-Fi only when needed (to sync time) and disconnects/turns
// the radio off the rest of the time, to minimize how long the device is on
// the network.
class WifiManager {
   public:
    // Tries each saved network in order, up to WIFI_CONNECT_TIMEOUT_MS each,
    // and only accepts one that can resolve the NTP servers. Without a prompt,
    // a network with no internet is skipped. Returns true on success.
    // poll services hardware controls during connection waits.
    bool connectNow(NoInternetPrompt prompt = nullptr, void (*poll)() = nullptr);
    // Disconnects and turns the Wi-Fi radio off entirely.
    void disconnect();
    bool isConnected() const;
    // True if the most recent connectNow() call failed.
    bool lastAttemptFailed() const { return failed; }

   private:
    bool failed = false;
};
