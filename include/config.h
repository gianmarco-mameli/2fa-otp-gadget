#pragma once

// ---------------------------------------------------------------------------
// Hardware configuration for the Waveshare ESP32-S3-Touch-LCD-1.47
// Pin numbers come from Waveshare's official Arduino_GFX demo (display) and
// community reference projects (touch/backlight/battery). Verify against the
// schematic (link in README.md) before relying on this for anything critical.
// ---------------------------------------------------------------------------

#ifndef BOARD_EPAPER
#define BOARD_EPAPER 0
#endif

#if BOARD_EPAPER
#define LCD_WIDTH 200
#define LCD_HEIGHT 200
#define LCD_ROTATION_NORMAL 0
#define LCD_ROTATION_FLIPPED 2
#define LCD_BRIGHTNESS_PERCENT 0
#define LCD_FLIP_180 0
#define TOUCH_SDA 47
#define TOUCH_SCL 48
#define TOUCH_RST 7
#define TOUCH_INT 21
#define POWER_BUTTON_PIN 18
#define POWER_HOLD_PIN 17
#define ACTIVITY_LED_PIN 3
#define POWER_LONG_PRESS_MS 1500UL
#define POWER_DEBOUNCE_MS 30UL
#define BATTERY_ADC_PIN 4
#define BATTERY_DIVIDER_NUMERATOR 2
#define BATTERY_DIVIDER_DENOMINATOR 1
#else
// --- Display (ST7789 over SPI, 172x320 native panel) ---
#define LCD_SCK 38
#define LCD_MOSI 39
#define LCD_DC 45
#define LCD_CS 21
#define LCD_RST 40
#define LCD_BL 46
// Backlight brightness from 0 (off) to 100 (full brightness).
#define LCD_BRIGHTNESS_PERCENT 20
#define LCD_WIDTH 172
#define LCD_HEIGHT 320
#define LCD_COL_OFFSET1 34
#define LCD_ROW_OFFSET1 0
#define LCD_COL_OFFSET2 34
#define LCD_ROW_OFFSET2 0
// Landscape only. Rotation 3 is the tested orientation; 1 is its exact 180 degree
// counterpart. The touch controller uses the same value.
#define LCD_ROTATION_NORMAL 1
#define LCD_ROTATION_FLIPPED 3
// First-boot default; change it later in the configuration portal.
#define LCD_FLIP_180 0
// Flip if colors look inverted (negative) on your panel.
#define LCD_IPS false

// --- Touch (AXS15231 over I2C) ---
#define TOUCH_SDA 42
#define TOUCH_SCL 41
#define TOUCH_RST 47
#define TOUCH_INT 48
#define BATTERY_ADC_PIN 12
#define BATTERY_DIVIDER_NUMERATOR 3
#define BATTERY_DIVIDER_DENOMINATOR 1
#endif
// Flip these if touch coordinates don't line up with what's drawn on screen.
#define TOUCH_SWAP_XY 0
#define TOUCH_INVERT_X 0
#define TOUCH_INVERT_Y 0

// Optional battery indication. The LCD board connects VBAT to GPIO12 through
// a 200k/100k divider. GPIO12 is ADC2, so sample only with Wi-Fi off.
#ifndef ENABLE_BATTERY
#define ENABLE_BATTERY 0
#endif
#ifndef ENABLE_BLUETOOTH
#define ENABLE_BLUETOOTH 0
#endif
#define BATTERY_SAMPLE_INTERVAL_MS 30000UL

// --- Wi-Fi / time sync ---
// These are operational timing defaults. Wi-Fi networks, NTP servers, and
// timezone are configured through the portal and stored in NVS.
#define WIFI_CONNECT_TIMEOUT_MS 15000  // per network in the list
#define NTP_RESYNC_INTERVAL_MS (60UL * 60UL * 1000UL)  // LCD resync / failed-sync retry

// --- Debugging ---
// Set to 1 to enable non-blocking debug output (dbgPrint/dbgPrintf).
// When disabled, debug calls are no-ops and the native USB CDC is not used.
#ifndef ENABLE_SERIAL_DEBUG
#define ENABLE_SERIAL_DEBUG 1
#endif

// --- UI ---
#define TOUCH_POLL_INTERVAL_MS 30
#if BOARD_EPAPER
#define UI_REFRESH_INTERVAL_MS 1000
#define BUTTONS_PER_PAGE 6
#else
#define UI_REFRESH_INTERVAL_MS 250
#define BUTTONS_PER_PAGE 6
#endif
#define OTP_FEEDBACK_MS 1200
#define LONG_PRESS_MS 550
#define SCREEN_SAVER_TIMEOUT_MS (30UL * 1000UL)
#define SCREENSAVER_UPDATE_INTERVAL_MS 60000UL
// A downward drag past this many pixels, within SWIPE_LOCK_MAX_MS and not
// mostly sideways, locks the screen and returns to the lock screen.
#define SWIPE_LOCK_MIN_DY 60
#define SWIPE_LOCK_MAX_MS 700

// --- Boot lock screen ---
#define LOCK_BACKOFF_AFTER_ATTEMPTS 3
#define LOCK_BACKOFF_MS 3000

// ---------------------------------------------------------------------------
// UI colors, as plain RGB565 (5-6-5 bit) values. These hex values are the
// intended colors shown on screen; no channel swapping is required.
// ---------------------------------------------------------------------------
#if BOARD_EPAPER
#define COLOR_BG_HEX 0xFFFF
#define COLOR_BUTTON_HEX 0x0000
#define COLOR_BUTTON_HIGHLIGHT_HEX 0xFFFF
#define COLOR_BUTTON_TEXT_HEX 0xFFFF
#define COLOR_TIMER_OK_HEX 0xFFFF
#define COLOR_TIMER_MID_HEX 0xFFFF
#define COLOR_TIMER_LOW_HEX 0xFFFF
#define COLOR_TIMER_TRACK_HEX 0x0000
#define COLOR_STATUS_OK_HEX 0x0000
#define COLOR_STATUS_BAD_HEX 0x0000
#define COLOR_STATUS_NEUTRAL_HEX 0x0000
#define COLOR_HINT_TEXT_HEX 0x0000
#define COLOR_SCREENSAVER_TEXT_HEX 0x0000
#define COLOR_LOCK_KEY_HEX 0x0000
#define COLOR_LOCK_DOT_EMPTY_HEX 0xFFFF
#define COLOR_LOCK_DOT_FILLED_HEX 0x0000
#define COLOR_LOCK_ERROR_HEX 0x0000
#else
#define COLOR_BG_HEX 0x0000                // black
#define COLOR_BUTTON_HEX 0x2965            // dark slate blue
#define COLOR_BUTTON_HIGHLIGHT_HEX 0x65BF  // light blue, confirms a tap
#define COLOR_BUTTON_TEXT_HEX 0xFFFF       // white
#define COLOR_TIMER_OK_HEX 0x07E0          // green, 0-80% of the period elapsed
#define COLOR_TIMER_MID_HEX 0xFFE0         // yellow, 80-90% elapsed
#define COLOR_TIMER_LOW_HEX 0xF800         // red, 90-100% elapsed
#define COLOR_TIMER_TRACK_HEX 0x18E3       // unfilled countdown bar track
#define COLOR_STATUS_OK_HEX 0x07E0         // green
#define COLOR_STATUS_BAD_HEX 0xF800        // red, an actual connect/sync failure
#define COLOR_STATUS_NEUTRAL_HEX 0x8410    // gray, idle by design (not an error)
#define COLOR_HINT_TEXT_HEX 0x8410         // gray
#define COLOR_SCREENSAVER_TEXT_HEX 0x4A69  // dim, easy on the eyes
#define COLOR_LOCK_KEY_HEX 0x2965          // lock screen keypad buttons
#define COLOR_LOCK_DOT_EMPTY_HEX 0x39C7
#define COLOR_LOCK_DOT_FILLED_HEX 0x07E0
#define COLOR_LOCK_ERROR_HEX 0xF800
#endif
