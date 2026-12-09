# esp_lcd_touch_axs5106l (vendor library placeholder)

This folder must contain the AXS15231 touch driver from Waveshare's official
demo package for the ESP32-S3-Touch-LCD-1.47. It is not published to the
PlatformIO/Arduino registries, so it can't be pulled in via `lib_deps` and has
to be copied in manually:

1. Download the demo zip from the Waveshare wiki "Resources" section:
   https://files.waveshare.com/wiki/ESP32-S3-Touch-LCD-1.47/ESP32-S3-Touch-LCD-1.47-Demo.zip
2. Inside the archive, find:
   `ESP32-S3-Touch-LCD-1.47-Demo/Arduino/libraries/esp_lcd_touch_axs5106l/`
3. Copy the contents of that folder into this folder
   (`lib/esp_lcd_touch_axs5106l/`), replacing this README.

Once copied, PlatformIO will build it automatically as a local library, and
`src/touch_driver.cpp` (which calls `bsp_touch_init`, `bsp_touch_read`,
`bsp_touch_get_coordinates`) will compile against it.
