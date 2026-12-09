#include <Arduino.h>
#include "config.h"
#include "display_driver.h"
#include "touch_driver.h"
#include "lock_screen.h"
#include "hid_keyboard.h"
#include "wifi_manager.h"
#include "time_sync.h"
#include "ui.h"
#include "debug_log.h"
#include "settings.h"
#include "config_portal.h"
#include "config_portal_server.h"

static Arduino_GFX *gfx = nullptr;
static TouchDriver touch;
static LockScreen lockScreen;
static HidKeyboard keyboard;
static WifiManager wifiManager;
static TimeSync timeSync;
static OtpUi ui;
static ConfigPortalServer configPortal;

static unsigned long lastSyncAttemptMs = 0;

static void drawPortalScreen() {
    const uint16_t background = COLOR_BG_HEX;
    const uint16_t text = COLOR_BUTTON_TEXT_HEX;
    const uint16_t button = COLOR_BUTTON_HEX;
    const uint16_t accent = COLOR_BUTTON_HIGHLIGHT_HEX;

    gfx->fillScreen(background);
    gfx->setTextColor(text);
    gfx->setTextSize(2);
    int16_t textX, textY;
    uint16_t textWidth, textHeight;
    gfx->getTextBounds("2fagadget.local", 0, 0, &textX, &textY, &textWidth,
                       &textHeight);
    gfx->setCursor((gfx->width() - textWidth) / 2, 28);
    gfx->print("2fagadget.local");
    gfx->getTextBounds(CONFIG_AP_IP, 0, 0, &textX, &textY, &textWidth,
                       &textHeight);
    gfx->setCursor((gfx->width() - textWidth) / 2, 54);
    gfx->print(CONFIG_AP_IP);

    const int16_t buttonX = 38;
    const int16_t buttonY = gfx->height() - 72;
    const int16_t buttonW = gfx->width() - 76;
    const int16_t buttonH = 42;
    gfx->fillRoundRect(buttonX, buttonY, buttonW, buttonH, 6, button);
    gfx->setTextColor(accent);
    gfx->setTextSize(2);
    gfx->setCursor(buttonX + 28, buttonY + 13);
    gfx->print("Restart device");
}

static bool portalRestartTapped() {
    int16_t x, y;
    if (!touch.getPoint(x, y)) {
        return false;
    }
    const int16_t buttonY = gfx->height() - 72;
    return x >= 38 && x < gfx->width() - 38 && y >= buttonY &&
           y < buttonY + 42;
}

// Unanswered prompts continue on their own so an unattended resync can't hang.
static const unsigned long NO_INTERNET_PROMPT_TIMEOUT_MS = 20000;

static void showStatusMessage(const char *text) {
    gfx->fillScreen(BLACK);
    gfx->setTextColor(WHITE);
    gfx->setTextSize(1);
    gfx->setCursor(10, 60);
    gfx->println(text);
}

static void drawCentered(const char *text, int16_t y, uint8_t size,
                         uint16_t color) {
    int16_t textX, textY;
    uint16_t textWidth, textHeight;
    gfx->setTextSize(size);
    gfx->setTextColor(color);
    gfx->getTextBounds(text, 0, 0, &textX, &textY, &textWidth, &textHeight);
    gfx->setCursor((gfx->width() - textWidth) / 2, y);
    gfx->print(text);
}

static void drawPromptButton(int16_t x, int16_t y, int16_t w, int16_t h,
                             const char *label) {
    int16_t textX, textY;
    uint16_t textWidth, textHeight;
    gfx->fillRoundRect(x, y, w, h, 6, COLOR_BUTTON_HEX);
    gfx->setTextSize(2);
    gfx->setTextColor(COLOR_BUTTON_TEXT_HEX);
    gfx->getTextBounds(label, 0, 0, &textX, &textY, &textWidth, &textHeight);
    gfx->setCursor(x + (w - textWidth) / 2, y + (h - textHeight) / 2);
    gfx->print(label);
}

static NoInternetChoice promptNoInternet(const char *ssid, bool lastNetwork) {
    const int16_t margin = 12;
    const int16_t gap = 12;
    const int16_t buttonH = 44;
    const int16_t buttonY = gfx->height() - buttonH - 16;
    const int16_t buttonW = (gfx->width() - margin * 2 - gap) / 2;
    const int16_t retryX = margin;
    const int16_t nextX = margin + buttonW + gap;

    gfx->fillScreen(COLOR_BG_HEX);
    uint8_t ssidSize = strlen(ssid) * 12 <= (size_t)gfx->width() - 16 ? 2 : 1;
    drawCentered(ssid, 14, ssidSize, COLOR_BUTTON_TEXT_HEX);
    drawCentered("Connected, but no internet", 44, 1, COLOR_STATUS_BAD_HEX);
    char hint[48];
    snprintf(hint, sizeof(hint), "%s automatically in %lu s",
             lastNetwork ? "Skipping" : "Next WiFi",
             NO_INTERNET_PROMPT_TIMEOUT_MS / 1000);
    drawCentered(hint, 60, 1, COLOR_HINT_TEXT_HEX);
    drawPromptButton(retryX, buttonY, buttonW, buttonH, "Retry");
    drawPromptButton(nextX, buttonY, buttonW, buttonH,
                     lastNetwork ? "Skip" : "Next WiFi");

    NoInternetChoice choice = NoInternetChoice::Next;
    int16_t x, y;
    bool wasPressed = true;  // ignore a finger already on the screen
    unsigned long start = millis();
    while (millis() - start < NO_INTERNET_PROMPT_TIMEOUT_MS) {
        bool pressed = touch.getPoint(x, y);
        if (pressed && !wasPressed && y >= buttonY && y < buttonY + buttonH) {
            if (x >= retryX && x < retryX + buttonW) {
                choice = NoInternetChoice::Retry;
                break;
            }
            if (x >= nextX && x < nextX + buttonW) {
                break;
            }
        }
        wasPressed = pressed;
        delay(TOUCH_POLL_INTERVAL_MS);
    }
    // Wait for release so the OTP list doesn't treat this tap as its own.
    while (touch.getPoint(x, y)) {
        delay(TOUCH_POLL_INTERVAL_MS);
    }

    showStatusMessage("Connecting WiFi...");
    return choice;
}

// Connects to Wi-Fi only for as long as it takes to sync time, then
// disconnects and turns the radio off - the device doesn't need to stay on
// the network to generate OTPs or type them over USB.
static void syncTimeOverWifi() {
    showStatusMessage("Connecting WiFi...");

    if (wifiManager.connectNow(promptNoInternet)) {
        showStatusMessage("Syncing time...");
        timeSync.syncNow();
    }

    wifiManager.disconnect();
    lastSyncAttemptMs = millis();
}

void setup() {
    Serial.begin(115200);
    settings().begin();
    dbgPrint("[Boot] Serial started");

    pinMode(BOOT_BUTTON_PIN, INPUT_PULLUP);
    unsigned long buttonWindowStart = millis();
    while (digitalRead(BOOT_BUTTON_PIN) == HIGH &&
           millis() - buttonWindowStart < 1500) {
        delay(10);
    }
    bool portalMode = digitalRead(BOOT_BUTTON_PIN) == LOW;

    touch.begin(settings().rotation() % 2 == 1 ? LCD_HEIGHT : LCD_WIDTH,
                settings().rotation() % 2 == 1 ? LCD_WIDTH : LCD_HEIGHT,
                settings().touchRotation());
    dbgPrint("[Boot] Touch init done");

    gfx = displayInit();
    dbgPrint("[Boot] Display init done");
    gfx->setTextColor(WHITE);
    gfx->setCursor(10, 60);
    gfx->println("Starting...");

    if (portalMode) {
        configPortal.begin();
        drawPortalScreen();
        bool wasPressed = false;
        while (true) {
            bool pressed = portalRestartTapped();
            if (pressed && !wasPressed) {
                ESP.restart();
            }
            wasPressed = pressed;
            configPortal.loop();
            delay(10);
        }
    }

    lockScreen.requireUnlock(gfx, &touch);
    dbgPrint("[Boot] Unlocked");

    keyboard.begin();
    dbgPrint("[Boot] HID keyboard ready");

    syncTimeOverWifi();

    ui.begin(gfx, &touch, &keyboard);
}

void loop() {
    if (millis() - lastSyncAttemptMs >= NTP_RESYNC_INTERVAL_MS) {
        syncTimeOverWifi();
        ui.redraw();
    }

    ui.loop(wifiManager.isConnected(), wifiManager.lastAttemptFailed(),
            timeSync.isSynced(), timeSync.lastSyncFailed());

    if (ui.consumeLockRequest()) {
        lockScreen.requireUnlock(gfx, &touch, timeSync.isSynced());
        ui.begin(gfx, &touch, &keyboard);
    }
}
