#pragma once
#include <Arduino.h>

// Wraps the ESP32-S3 native USB HID keyboard so the rest of the app doesn't
// need to know about USB/TinyUSB details.
class HidKeyboard {
   public:
    void begin();
    // Types each character of `text` as a keystroke, as if on a keyboard.
    // Selects one transport for the entire message; never switches mid-code.
    bool typeString(const String &text, bool sendEnter);

   private:
    bool started = false;
};
