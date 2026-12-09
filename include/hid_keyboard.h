#pragma once
#include <Arduino.h>

// Wraps the ESP32-S3 native USB HID keyboard so the rest of the app doesn't
// need to know about USB/TinyUSB details.
class HidKeyboard {
   public:
    void begin();
    // Types each character of `text` as a keystroke, as if on a keyboard.
    void typeString(const String &text);
    // Sends a standalone Enter/Return keystroke.
    void pressEnter();

   private:
    bool started = false;
};
