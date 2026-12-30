#include "board_power.h"
#include "config.h"
#include "display_driver.h"
#include "settings.h"
#include "debug_log.h"

#if BOARD_EPAPER
#include <esp_sleep.h>
#include <driver/rtc_io.h>

static bool armed = false;
static bool rawPressed = false;
static bool stablePressed = false;
static bool tracking = false;
static unsigned long rawChangedAt = 0;
static unsigned long pressedAt = 0;

[[noreturn]] static void powerOff() {
    digitalWrite(ACTIVITY_LED_PIN, HIGH);
    // The held PWR button still supplies power; wait for release before
    // dropping the latch and arming the active-low wake source.
    unsigned long releasedAt = millis();
    while (millis() - releasedAt < POWER_DEBOUNCE_MS) {
        if (digitalRead(POWER_BUTTON_PIN) == LOW) releasedAt = millis();
        delay(10);
    }
    ESP_ERROR_CHECK(esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL));
    ESP_ERROR_CHECK(rtc_gpio_pullup_en((gpio_num_t)POWER_BUTTON_PIN));
    ESP_ERROR_CHECK(rtc_gpio_pulldown_dis((gpio_num_t)POWER_BUTTON_PIN));
    ESP_ERROR_CHECK(esp_sleep_enable_ext0_wakeup((gpio_num_t)POWER_BUTTON_PIN, 0));
    digitalWrite(POWER_HOLD_PIN, LOW);
    esp_deep_sleep_start();
}
#endif

void boardPowerBegin() {
#if BOARD_EPAPER
    pinMode(POWER_HOLD_PIN, OUTPUT);
    digitalWrite(POWER_HOLD_PIN, HIGH);
    ESP_ERROR_CHECK(rtc_gpio_deinit((gpio_num_t)POWER_BUTTON_PIN));
    pinMode(POWER_BUTTON_PIN, INPUT_PULLUP);
    bool wakingFromButton = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0;
    if (wakingFromButton || digitalRead(POWER_BUTTON_PIN) == LOW) {
        unsigned long start = millis();
        while (digitalRead(POWER_BUTTON_PIN) == LOW &&
               millis() - start < POWER_LONG_PRESS_MS) {
            delay(10);
        }
        if (millis() - start < POWER_LONG_PRESS_MS) powerOff();
    }
    digitalWrite(ACTIVITY_LED_PIN, LOW);
    pinMode(ACTIVITY_LED_PIN, OUTPUT);
    // Ignore the power-on hold until the button has been released.
    armed = false;
    tracking = false;
    rawPressed = stablePressed = digitalRead(POWER_BUTTON_PIN) == LOW;
    rawChangedAt = millis();
#endif
}

bool boardPowerPoll(Arduino_GFX *gfx) {
#if BOARD_EPAPER
    unsigned long now = millis();
    bool pressed = digitalRead(POWER_BUTTON_PIN) == LOW;
    if (pressed != rawPressed) {
        rawPressed = pressed;
        rawChangedAt = now;
    }
    if (now - rawChangedAt < POWER_DEBOUNCE_MS) return false;
    bool released = false;
    if (pressed != stablePressed) {
        stablePressed = pressed;
        if (pressed && armed) {
            tracking = true;
            pressedAt = rawChangedAt;
        } else if (!pressed) {
            released = tracking;
            armed = true;
        }
    }
    if (!tracking) {
        if (!pressed) armed = true;
        return false;
    }
    unsigned long duration = (released ? rawChangedAt : now) - pressedAt;
    if (duration >= POWER_LONG_PRESS_MS) {
        dbgPrint("[Power] Clearing display before shutdown\n");
        displayPrepareShutdown();
        powerOff();
    }
    if (!released) return false;
    tracking = false;
    if (settings().lockPasscode()[0] == '\0') {
        dbgPrint("[Power] Configure a lock PIN before short-press locking\n");
        gfx->fillRect(0, 0, gfx->width(), 24, COLOR_BG_HEX);
        gfx->setTextColor(COLOR_STATUS_OK_HEX);
        gfx->setTextSize(1);
        gfx->setCursor(2, 4);
        gfx->print("Configure lock PIN");
        displayPresent(true);
        return false;
    }
    return true;
#else
    (void)gfx;
    return false;
#endif
}
