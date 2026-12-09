#pragma once
#include <Arduino.h>

// Thin wrapper around the vendor AXS15231 touch driver so the UI code
// doesn't depend directly on Waveshare's demo API.
//
// REQUIRES: the "esp_lcd_touch_axs5106l" library from Waveshare's
// ESP32-S3-Touch-LCD-1.47 demo package copied into lib/esp_lcd_touch_axs5106l
// (see README.md). That library provides bsp_touch_init/read/get_coordinates.
class TouchDriver {
   public:
    void begin(int16_t screenWidth, int16_t screenHeight, uint8_t rotation);
    // Polls the controller and returns true if a finger is currently down,
    // writing screen-space coordinates into x/y.
    bool getPoint(int16_t &x, int16_t &y);
};
