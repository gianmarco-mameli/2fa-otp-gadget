#include "hid_keyboard.h"
#include <USB.h>
#include <USBHIDKeyboard.h>

static USBHIDKeyboard keyboard;

void HidKeyboard::begin() {
    USB.begin();
    keyboard.begin();
    started = true;
    Serial.println("[HID] USB keyboard ready");
}

void HidKeyboard::typeString(const String &text) {
    if (!started) {
        return;
    }
    for (size_t i = 0; i < text.length(); ++i) {
        keyboard.write(text[i]);
        delay(10);  // small gap so the host reliably registers each key
    }
}

void HidKeyboard::pressEnter() {
    if (!started) {
        return;
    }
    keyboard.write(KEY_RETURN);
}
