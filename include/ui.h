#pragma once
#include <Arduino_GFX_Library.h>
#include <time.h>
#include "secrets_types.h"
#include "touch_driver.h"
#include "hid_keyboard.h"
#include "config.h"
#include "screensaver.h"

// Draws a paginated grid of persisted TOTP and static PIN entries, and handles
// touch taps: tapping a name types the current OTP code (or fixed PIN) via
// the selected USB/Bluetooth keyboard transport. Long-pressing an entry
// shows its preview full-screen.
class OtpUi {
   public:
    void begin(Arduino_GFX *gfx, TouchDriver *touch, HidKeyboard *keyboard);

    // Call frequently from loop(). Handles touch polling (with its own
    // internal timing) and periodic redraws of the countdown bars/clock.
    // wifiConnected/timeSynced reflect the current state; wifiFailed/
    // timeFailed indicate the most recent connect/sync attempt didn't
    // succeed (shown in red), as opposed to being idle/off by design.
    void loop(bool wifiConnected, bool wifiFailed, bool timeSynced,
              bool timeFailed);

    // True if a swipe-down-to-lock gesture fired since the last check; reading
    // this clears the flag.
    bool consumeLockRequest();

    // Repaints the current view after something else drew over the screen.
    void redraw();
    // Close overlays without treating the closing touch as an OTP tap.
    void showList();

   private:
    struct Button {
        int16_t x, y, w, h;
        uint8_t textSize;
        size_t itemIndex;
    };

    enum State { STATE_LIST, STATE_FULLSCREEN, STATE_SCREENSAVER };

    Arduino_GFX *gfx = nullptr;
    TouchDriver *touch = nullptr;
    HidKeyboard *keyboard = nullptr;

    Button buttons[BUTTONS_PER_PAGE];
    uint8_t buttonCount = 0;
    size_t page = 0;
    size_t pageCount = 1;

    State state = STATE_LIST;

    unsigned long lastTouchPollMs = 0;
    unsigned long lastUiRefreshMs = 0;
    unsigned long lastStatusBarMs = 0;
    unsigned long keyboardErrorMs = 0;
    bool keyboardErrorVisible = false;
    unsigned long lastActivityMs = 0;
    bool wasPressed = false;

    // Press tracking, used to tell a short tap from a long press. -1 means
    // "no item".
    unsigned long pressStartMs = 0;
    bool longPressFired = false;
    long pressedIndex = -1;

    // Tracks the drag path of the current press, used to detect a
    // swipe-down-to-lock gesture.
    int16_t touchStartX = 0;
    int16_t touchStartY = 0;
    int16_t lastTouchX = 0;
    int16_t lastTouchY = 0;
    bool lockRequested = false;

    // Briefly highlights the tapped button to confirm the code/PIN was
    // typed, instead of showing it on screen.
    long highlightedIndex = -1;
    unsigned long highlightUntilMs = 0;

    // Full-screen OTP view state (static PINs don't support long-press).
    long fullscreenIndex = -1;
    String fullscreenCode;

    Screensaver screensaver;

    // Cached from the most recent loop() call, for use in draw helpers that
    // don't otherwise receive these as parameters.
    bool wifiConnectedCached = false;
    bool wifiFailedCached = false;
    bool timeSyncedCached = false;
    bool timeFailedCached = false;

    void layoutPage();
    void drawStatusBar(bool wifiConnected, bool wifiFailed, bool timeSynced,
                        bool timeFailed);
    void drawButtons();
    void drawCountdowns();
    long buttonAt(int16_t x, int16_t y) const;
    void handleTap(size_t itemIndex);

    void enterFullscreen(size_t itemIndex);
    void exitFullscreen();
    void drawFullscreen(bool force);

    void enterScreensaver();
    void exitScreensaver();
};
