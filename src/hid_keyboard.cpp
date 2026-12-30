#include "hid_keyboard.h"
#include <USB.h>
#include <USBHIDKeyboard.h>
#include "ble_keyboard.h"

static USBHIDKeyboard keyboard;

void HidKeyboard::begin() {
    USB.begin();
    keyboard.begin();
    bleKeyboardBegin();
    started = true;
    Serial.println("[HID] USB keyboard ready");
}

bool HidKeyboard::typeString(const String &text, bool sendEnter) {
    if (!started) {
        Serial.println("[HID] Keyboard not initialized");
        return false;
    }
    bool useBle = bleKeyboardReady();
    if (useBle && !bleKeyboardInputReady()) {
        Serial.println("[HID] Bluetooth host has not enabled keyboard notifications");
        return false;
    }
    if (!useBle && !USB) {
        Serial.println("[HID] No connected keyboard host");
        return false;
    }
    for (size_t i = 0; i < text.length(); ++i) {
        bool sent = useBle ? bleKeyboardWrite(text[i])
                           : USB && keyboard.write(text[i]) == 1;
        if (!sent) {
            Serial.println("[HID] Keyboard send failed");
            return false;
        }
        delay(10);  // small gap so the host reliably registers each key
    }
    if (sendEnter) {
        return useBle ? bleKeyboardWrite(KEY_RETURN)
                      : USB && keyboard.write(KEY_RETURN) == 1;
    }
    return true;
}
