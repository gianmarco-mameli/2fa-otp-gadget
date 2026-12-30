#include "touch_driver.h"
#include <Wire.h>
#include "config.h"
#include "debug_log.h"
#if BOARD_EPAPER

static constexpr uint8_t FT6336_ADDRESS = 0x38;

static bool readTouchRegisters(uint8_t reg, uint8_t *data, uint8_t length) {
    Wire.beginTransmission(FT6336_ADDRESS);
    Wire.write(reg);
    uint8_t status = Wire.endTransmission(false);
    if (status != 0) {
        return false;
    }
    if (Wire.requestFrom(FT6336_ADDRESS, length) != length) {
        while (Wire.available()) Wire.read();
        return false;
    }
    for (uint8_t i = 0; i < length; ++i) {
        data[i] = Wire.read();
    }
    return true;
}

bool TouchDriver::begin(int16_t, int16_t, uint8_t rotationIn) {
    rotation = rotationIn;
    if (!Wire.begin(TOUCH_SDA, TOUCH_SCL, 400000)) {
        dbgPrint("[Touch] I2C initialization failed\n");
        return false;
    }
    pinMode(TOUCH_INT, INPUT_PULLUP);
    pinMode(TOUCH_RST, OUTPUT);
    // Waveshare's FT6336 example uses a 100 ms high/low/high reset.
    digitalWrite(TOUCH_RST, HIGH);
    delay(100);
    digitalWrite(TOUCH_RST, LOW);
    delay(100);
    digitalWrite(TOUCH_RST, HIGH);
    delay(100);

    uint8_t count;
    readFailed = !readTouchRegisters(0x02, &count, 1);
    if (readFailed) {
        dbgPrint("[Touch] FT6336 not responding at I2C address 0x38\n");
        return false;
    }
    dbgPrint("[Touch] FT6336 ready\n");
    return true;
}

bool TouchDriver::getPoint(int16_t &x, int16_t &y) {
    uint8_t count = 0;
    uint8_t point[4];
    bool ok = readTouchRegisters(0x02, &count, 1);
    if (ok && (count & 0x0f)) {
        ok = readTouchRegisters(0x03, point, sizeof(point));
    }
    if (!ok) {
        if (!readFailed) dbgPrint("[Touch] FT6336 I2C read failed\n");
        readFailed = true;
        return false;
    }
    if (readFailed) dbgPrint("[Touch] FT6336 I2C reads recovered\n");
    readFailed = false;
    if (!(count & 0x0f)) return false;

    int16_t rawX = ((point[0] & 0x0f) << 8) | point[1];
    int16_t rawY = ((point[2] & 0x0f) << 8) | point[3];
    if (rawX >= LCD_WIDTH || rawY >= LCD_HEIGHT) {
        dbgPrint("[Touch] Point outside display bounds\n");
        return false;
    }
    x = rawX;
    y = rawY;
    if (rotation == LCD_ROTATION_FLIPPED) {
        x = LCD_WIDTH - 1 - x;
        y = LCD_HEIGHT - 1 - y;
    }
    return true;
}
#else
#include "esp_lcd_touch_axs5106l.h"  // provided by vendor library, see header

static touch_data_t touchData;

bool TouchDriver::begin(int16_t screenWidth, int16_t screenHeight,
                         uint8_t rotation) {
    Wire.begin(TOUCH_SDA, TOUCH_SCL);
    bsp_touch_init(&Wire, TOUCH_RST, TOUCH_INT, rotation, screenWidth,
                   screenHeight);
    return true;
}
bool TouchDriver::getPoint(int16_t &x, int16_t &y) {
    bsp_touch_read();
    bool pressed = bsp_touch_get_coordinates(&touchData);
    if (!pressed) {
        return false;
    }

    int16_t rawX = touchData.coords[0].x;
    int16_t rawY = touchData.coords[0].y;

#if TOUCH_SWAP_XY
    int16_t tmp = rawX;
    rawX = rawY;
    rawY = tmp;
#endif
#if TOUCH_INVERT_X
    rawX = LCD_HEIGHT - rawX;  // landscape width equals native panel height
#endif
#if TOUCH_INVERT_Y
    rawY = LCD_WIDTH - rawY;
#endif

    x = rawX;
    y = rawY;
    return true;
}
#endif
