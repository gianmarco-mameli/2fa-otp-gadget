#include "touch_driver.h"
#include <Wire.h>
#include "config.h"
#include "esp_lcd_touch_axs5106l.h"  // provided by vendor library, see header

static touch_data_t touchData;

void TouchDriver::begin(int16_t screenWidth, int16_t screenHeight,
                         uint8_t rotation) {
    Wire.begin(TOUCH_SDA, TOUCH_SCL);
    bsp_touch_init(&Wire, TOUCH_RST, TOUCH_INT, rotation, screenWidth,
                   screenHeight);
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
