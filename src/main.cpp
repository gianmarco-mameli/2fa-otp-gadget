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
#include "ble_keyboard.h"
#include "board_power.h"
#if ENABLE_BLUETOOTH
#include "boot_double_press.h"
#endif

static Arduino_GFX *gfx = nullptr;
static TouchDriver touch;
static LockScreen lockScreen;
static HidKeyboard keyboard;
static WifiManager wifiManager;
static TimeSync timeSync;
static OtpUi ui;
static ConfigPortalServer configPortal;

static unsigned long lastSyncAttemptMs = 0;

#if ENABLE_BLUETOOTH
static BootDoublePress bootButton;
static portMUX_TYPE bootButtonMux = portMUX_INITIALIZER_UNLOCKED;
static bool bluetoothMenu = false;
static bool menuTouchDown = false;

static void IRAM_ATTR bootButtonEdge() {
    bool pressed = digitalRead(BOOT_BUTTON_PIN) == LOW;
    uint32_t now = millis();
    portENTER_CRITICAL_ISR(&bootButtonMux);
    bootButton.edge(pressed, now);
    portEXIT_CRITICAL_ISR(&bootButtonMux);
}

static void resetBootButton() {
    portENTER_CRITICAL(&bootButtonMux);
    bootButton.reset(digitalRead(BOOT_BUTTON_PIN) == LOW, millis());
    portEXIT_CRITICAL(&bootButtonMux);
}

static bool bootDoublePressed() {
    portENTER_CRITICAL(&bootButtonMux);
    bool pressed = bootButton.consume();
    portEXIT_CRITICAL(&bootButtonMux);
    return pressed;
}
#endif

static void lockDevice(bool startWithScreensaver) {
    bleKeyboardSetPairingAllowed(false);
    lockScreen.requireUnlock(gfx, &touch, timeSync.isSynced(), startWithScreensaver);
    bleKeyboardSetPairingAllowed(true);
#if ENABLE_BLUETOOTH
    bluetoothMenu = false;
    resetBootButton();
#endif
}

static void drawPortalScreen() {
    const uint16_t background = COLOR_BG_HEX;
    const uint16_t text = BOARD_EPAPER ? COLOR_STATUS_OK_HEX : COLOR_BUTTON_TEXT_HEX;
    const uint16_t button = COLOR_BUTTON_HEX;
    const uint16_t accent = BOARD_EPAPER ? COLOR_BUTTON_TEXT_HEX : COLOR_BUTTON_HIGHLIGHT_HEX;

    gfx->fillScreen(background);
    gfx->setTextColor(text);
    gfx->setTextSize(BOARD_EPAPER ? 1 : 2);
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
    gfx->setTextSize(BOARD_EPAPER ? 1 : 2);
    gfx->setCursor(buttonX + (BOARD_EPAPER ? 20 : 28), buttonY + 13);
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
    gfx->fillScreen(COLOR_BG_HEX);
    gfx->setTextColor(BOARD_EPAPER ? COLOR_HINT_TEXT_HEX : WHITE);
    gfx->setTextSize(2);
    gfx->setTextWrap(true);
    gfx->setCursor(10, 60);
    gfx->println(text);
    displayPresent();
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
    gfx->setTextSize(BOARD_EPAPER ? 1 : 2);
    gfx->setTextColor(COLOR_BUTTON_TEXT_HEX);
    gfx->getTextBounds(label, 0, 0, &textX, &textY, &textWidth, &textHeight);
    gfx->setCursor(x + (w - textWidth) / 2, y + (h - textHeight) / 2);
    gfx->print(label);
}

#if ENABLE_BLUETOOTH
static void drawBluetoothMenu(const char *error = nullptr) {
    gfx->fillScreen(COLOR_BG_HEX);
    uint16_t color = BOARD_EPAPER ? COLOR_STATUS_OK_HEX : COLOR_BUTTON_TEXT_HEX;
    drawCentered("Bluetooth", 8, 2, color);
    int16_t x = 12, width = gfx->width() - 24;
    int16_t height = 45;
    drawPromptButton(x, 35, width, height, "Pair new device");
    drawPromptButton(x, 88, width, height,
                     bleKeyboardEnabled() ? "Turn Bluetooth off" : "Turn Bluetooth on");
    if (error) {
        gfx->setTextSize(1);
        gfx->setTextColor(color);
        gfx->setCursor(4, gfx->height() - 26);
        gfx->print(error);
    } else {
        drawCentered("Double BOOT to close", gfx->height() - 18, 1, color);
    }
    displayPresent(true);
}

static void pollBluetoothMenu() {
    int16_t x, y;
    bool pressed = touch.getPoint(x, y);
    if (pressed && !menuTouchDown && x >= 12 && x < gfx->width() - 12) {
        String error;
        bool action = false, success = false;
        if (y >= 35 && y < 80) {
            action = true;
            success = bleKeyboardStartPairing(error);
        } else if (y >= 88 && y < 133) {
            action = true;
            success = bleKeyboardSetEnabled(!bleKeyboardEnabled(), error);
        }
        if (action) {
            if (success) {
                showStatusMessage(y < 80 ? "Pairing..."
                                         : bleKeyboardEnabled() ? "Bluetooth on"
                                                                : "Bluetooth off");
                displayPresent(true);
                delay(800);
                bluetoothMenu = false;
                ui.showList();
            } else {
                drawBluetoothMenu(error.c_str());
            }
        }
    }
    menuTouchDown = pressed;
}
#endif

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
    drawCentered(ssid, 14, ssidSize,
                 BOARD_EPAPER ? COLOR_STATUS_OK_HEX : COLOR_BUTTON_TEXT_HEX);
    drawCentered("Connected, but no internet", 44, 1, COLOR_STATUS_BAD_HEX);
    char hint[48];
    snprintf(hint, sizeof(hint), "%s automatically in %lu s",
             lastNetwork ? "Skipping" : "Next WiFi",
             NO_INTERNET_PROMPT_TIMEOUT_MS / 1000);
    drawCentered(hint, 60, 1, COLOR_HINT_TEXT_HEX);
    drawPromptButton(retryX, buttonY, buttonW, buttonH, "Retry");
    drawPromptButton(nextX, buttonY, buttonW, buttonH,
                     lastNetwork ? "Skip" : "Next WiFi");
    displayPresent();

    NoInternetChoice choice = NoInternetChoice::Next;
    int16_t x, y;
    bool wasPressed = true;  // ignore a finger already on the screen
    unsigned long start = millis();
    while (millis() - start < NO_INTERNET_PROMPT_TIMEOUT_MS) {
        if (boardPowerPoll(gfx)) {
            lockDevice(true);
            break;
        }
        displayPresent();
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
        if (boardPowerPoll(gfx)) lockDevice(true);
        delay(TOUCH_POLL_INTERVAL_MS);
    }

    showStatusMessage("Connecting WiFi...");
    return choice;
}

static void pollPowerDuringSync() {
    if (boardPowerPoll(gfx)) {
        lockDevice(true);
        showStatusMessage("Synchronizing...");
    }
}

// Connects to Wi-Fi only for as long as it takes to sync time, then
// disconnects and turns the radio off - the device doesn't need to stay on
// the network to generate OTPs or type them over USB.
static void syncTimeOverWifi() {
    showStatusMessage("Connecting WiFi...");

    if (wifiManager.connectNow(promptNoInternet, pollPowerDuringSync)) {
        showStatusMessage("Syncing time...");
        timeSync.syncNow(pollPowerDuringSync);
    }

    wifiManager.disconnect();
    lastSyncAttemptMs = millis();
}

void setup() {
    boardPowerBegin();
#if BOARD_EPAPER
    pinMode(6, OUTPUT);
    digitalWrite(6, LOW);
#endif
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

    bool touchReady = touch.begin(
        settings().rotation() % 2 == 1 ? LCD_HEIGHT : LCD_WIDTH,
        settings().rotation() % 2 == 1 ? LCD_WIDTH : LCD_HEIGHT,
        settings().touchRotation());

    timeSync.begin();
    gfx = displayInit();
    if (!gfx) {
        Serial.println("[Boot] Display initialization failed");
        while (true) delay(1000);
    }
    dbgPrint("[Boot] Display init done");
    if (!touchReady && !portalMode) {
        showStatusMessage("Touch init failed (I2C 0x38)");
        displayPresent(true);
        while (true) {
            boardPowerPoll(gfx);
            delay(100);
        }
    }
    if (touchReady) dbgPrint("[Boot] Touch init done");
    showStatusMessage("Starting...");

    if (portalMode) {
        configPortal.begin();
        drawPortalScreen();
        bool wasPressed = false;
        while (true) {
            if (boardPowerPoll(gfx)) {
                lockDevice(true);
                drawPortalScreen();
            }
            displayPresent();
            bool pressed = portalRestartTapped();
            if (pressed && !wasPressed) {
                ESP.restart();
            }
            wasPressed = pressed;
            configPortal.loop();
            delay(10);
        }
    }

    lockScreen.requireUnlock(gfx, &touch, timeSync.isSynced());
    dbgPrint("[Boot] Unlocked");

    if (!timeSync.isSynced()) syncTimeOverWifi();

    keyboard.begin();
    dbgPrint("[Boot] HID keyboard ready");

    ui.begin(gfx, &touch, &keyboard);
#if ENABLE_BLUETOOTH
    resetBootButton();
    attachInterrupt(digitalPinToInterrupt(BOOT_BUTTON_PIN), bootButtonEdge, CHANGE);
#endif
}

void loop() {
    if (boardPowerPoll(gfx)) {
        lockDevice(true);
        ui.begin(gfx, &touch, &keyboard);
        return;
    }
    bleKeyboardUpdateBattery();
    static int32_t shownPasskey = -1;
    int32_t passkey = bleKeyboardPasskey();
    if (passkey >= 0) {
        if (shownPasskey != passkey) {
            gfx->fillScreen(COLOR_BG_HEX);
            drawCentered("Bluetooth pairing", 40, 1, COLOR_STATUS_OK_HEX);
            char text[7];
            snprintf(text, sizeof(text), "%06ld", (long)passkey);
            drawCentered(text, 70, 3, COLOR_STATUS_OK_HEX);
            drawCentered("Enter on your host", 110, 1, COLOR_STATUS_OK_HEX);
            shownPasskey = passkey;
        }
#if ENABLE_BLUETOOTH
        resetBootButton();
#endif
        displayPresent();
        delay(10);
        return;
    }
    if (shownPasskey >= 0) {
        shownPasskey = -1;
#if ENABLE_BLUETOOTH
        if (bluetoothMenu) drawBluetoothMenu();
        else
#endif
            ui.redraw();
    }
#if ENABLE_BLUETOOTH
    if (bootDoublePressed()) {
        bluetoothMenu = !bluetoothMenu;
        if (bluetoothMenu) {
            menuTouchDown = true;
            drawBluetoothMenu();
        } else {
            ui.showList();
        }
    }
    if (bluetoothMenu) {
        pollBluetoothMenu();
        displayPresent();
        delay(TOUCH_POLL_INTERVAL_MS);
        return;
    }
#endif
    if (
#if BOARD_EPAPER
        !timeSync.isSynced() &&
#endif
        millis() - lastSyncAttemptMs >= NTP_RESYNC_INTERVAL_MS) {
        syncTimeOverWifi();
        ui.redraw();
    }

    ui.loop(wifiManager.isConnected(), wifiManager.lastAttemptFailed(),
            timeSync.isSynced(), timeSync.lastSyncFailed());
    displayPresent();

    if (ui.consumeLockRequest()) {
        lockDevice(false);
        ui.begin(gfx, &touch, &keyboard);
    }
}
