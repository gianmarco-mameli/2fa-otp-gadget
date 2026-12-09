#include "ui.h"
#include "config.h"
#include "settings.h"
#include "totp.h"
#include <math.h>

static const uint16_t COLOR_BG = COLOR_BG_HEX;
static const uint16_t COLOR_BUTTON = COLOR_BUTTON_HEX;
static const uint16_t COLOR_BUTTON_HIGHLIGHT = COLOR_BUTTON_HIGHLIGHT_HEX;
static const uint16_t COLOR_BUTTON_TEXT = COLOR_BUTTON_TEXT_HEX;
static const uint16_t COLOR_TIMER_OK = COLOR_TIMER_OK_HEX;
static const uint16_t COLOR_TIMER_MID = COLOR_TIMER_MID_HEX;
static const uint16_t COLOR_TIMER_LOW = COLOR_TIMER_LOW_HEX;
static const uint16_t COLOR_TIMER_TRACK = COLOR_TIMER_TRACK_HEX;
static const uint16_t COLOR_STATUS_OK = COLOR_STATUS_OK_HEX;
static const uint16_t COLOR_STATUS_BAD = COLOR_STATUS_BAD_HEX;
static const uint16_t COLOR_STATUS_NEUTRAL = COLOR_STATUS_NEUTRAL_HEX;
static const uint16_t COLOR_HINT_TEXT = COLOR_HINT_TEXT_HEX;

// Green for most of the period, yellow as it gets close to expiring, red
// right before it refreshes.
static uint16_t timerColorFor(uint32_t remaining, uint32_t periodSeconds) {
    float elapsedFraction = 1.0f - (float)remaining / (float)periodSeconds;
    if (elapsedFraction >= 0.90f) {
        return COLOR_TIMER_LOW;
    }
    if (elapsedFraction >= 0.80f) {
        return COLOR_TIMER_MID;
    }
    return COLOR_TIMER_OK;
}

// Picks a cols x rows grid that suits how many buttons are on this page,
// instead of always reserving a fixed 3x2 grid regardless of OTP count.
static void gridSizeFor(uint8_t n, int16_t areaW, int16_t areaH, int16_t &cols,
                        int16_t &rows) {
    static const int16_t table[9][2] = {
        {1, 1},  // 0 (unused)
        {1, 1},  // 1
        {2, 1},  // 2
        {3, 1},  // 3
        {2, 2},  // 4
        {3, 2},  // 5
        {3, 2},  // 6
        {4, 2},  // 7
        {4, 2},  // 8
    };
    if (n >= 1 && n <= 8) {
        cols = table[n][0];
        rows = table[n][1];
        return;
    }
    // Fallback for larger BUTTONS_PER_PAGE settings: approximate a grid
    // matching the available area's aspect ratio.
    float aspect = areaH > 0 ? (float)areaW / (float)areaH : 1.0f;
    cols = (int16_t)(sqrtf((float)n * aspect) + 0.5f);
    if (cols < 1) {
        cols = 1;
    }
    rows = (n + cols - 1) / cols;
}

static size_t totalItemCount() {
    return settings().otpCount() + settings().staticPinCount();
}
static bool isOtpIndex(size_t idx) {
    return idx < settings().otpCount();
}
static const char *itemName(size_t idx) {
    return isOtpIndex(idx) ? settings().otp(idx).name
                           : settings().staticPin(idx - settings().otpCount()).name;
}

void OtpUi::begin(Arduino_GFX *gfxIn, TouchDriver *touchIn,
                   HidKeyboard *keyboardIn) {
    gfx = gfxIn;
    touch = touchIn;
    keyboard = keyboardIn;

    pageCount = (totalItemCount() + BUTTONS_PER_PAGE - 1) / BUTTONS_PER_PAGE;
    if (pageCount == 0) {
        pageCount = 1;
    }
    layoutPage();
    drawButtons();
    lastActivityMs = millis();
}

bool OtpUi::consumeLockRequest() {
    bool requested = lockRequested;
    lockRequested = false;
    return requested;
}

void OtpUi::redraw() {
    if (state == STATE_SCREENSAVER) {
        lastUiRefreshMs = 0;  // the screensaver repaints fully on its next tick
        return;
    }
    if (state == STATE_FULLSCREEN) {
        drawFullscreen(true);
    } else {
        drawStatusBar(wifiConnectedCached, wifiFailedCached, timeSyncedCached,
                      timeFailedCached);
        drawButtons();
    }
    lastStatusBarMs = millis();
    lastUiRefreshMs = millis();
}

void OtpUi::layoutPage() {
    buttonCount = 0;
    size_t start = page * BUTTONS_PER_PAGE;
    size_t end = min(start + (size_t)BUTTONS_PER_PAGE, totalItemCount());
    size_t n = end - start;
    if (n == 0) {
        return;
    }

    const int16_t marginX = 8;
    const int16_t marginTop = 26;    // leave room for status bar
    const int16_t marginBottom = 18; // leave room for page indicator
    const int16_t gap = 6;

    int16_t areaW = gfx->width() - marginX * 2;
    int16_t areaH = gfx->height() - marginTop - marginBottom;

    int16_t cols, rows;
    gridSizeFor((uint8_t)n, areaW, areaH, cols, rows);

    int16_t btnW = (areaW - gap * (cols - 1)) / cols;
    int16_t btnH = (areaH - gap * (rows - 1)) / rows;
    // Bigger buttons (fewer items per page) get bigger, easier-to-read text.
    uint8_t textSize = btnH >= 100 ? 3 : 2;

    for (size_t i = start; i < end; ++i) {
        size_t idx = i - start;
        int16_t col = idx % cols;
        int16_t row = idx / cols;

        Button b;
        b.x = marginX + col * (btnW + gap);
        b.y = marginTop + row * (btnH + gap);
        b.w = btnW;
        b.h = btnH;
        b.textSize = textSize;
        b.itemIndex = i;
        buttons[buttonCount++] = b;
    }
}

void OtpUi::drawStatusBar(bool wifiConnected, bool wifiFailed, bool timeSynced,
                          bool timeFailed) {
    gfx->fillRect(0, 0, gfx->width(), 20, COLOR_BG);
    gfx->setTextSize(1);

    char clockBuf[9] = "--:--:--";
    if (timeSynced) {
        time_t now = time(nullptr);
        struct tm tmNow;
        localtime_r(&now, &tmNow);
        snprintf(clockBuf, sizeof(clockBuf), "%02d:%02d:%02d", tmNow.tm_hour,
                 tmNow.tm_min, tmNow.tm_sec);
    }

    // Wi-Fi is only connected briefly to sync time, then turned off on
    // purpose - that's not a failure, so it gets a neutral color. Red is
    // reserved for an actual failed connect/sync attempt.
    const char *wifiText = wifiConnected ? "WiFi" : (wifiFailed ? "WiFi" : "WiFi off");
    uint16_t wifiColor = wifiFailed ? COLOR_STATUS_BAD
                         : wifiConnected ? COLOR_STATUS_OK
                                         : COLOR_STATUS_NEUTRAL;
    uint16_t clockColor = timeFailed ? COLOR_STATUS_BAD
                          : timeSynced ? COLOR_BUTTON_TEXT
                                       : COLOR_STATUS_NEUTRAL;

    int16_t x1, y1;
    uint16_t wifiW, wifiH, clockW, clockH;
    gfx->getTextBounds(wifiText, 0, 0, &x1, &y1, &wifiW, &wifiH);
    gfx->getTextBounds(clockBuf, 0, 0, &x1, &y1, &clockW, &clockH);

    const int16_t gap = 10;
    int16_t startX = (gfx->width() - (wifiW + gap + clockW)) / 2;

    gfx->setTextColor(wifiColor);
    gfx->setCursor(startX, 6);
    gfx->print(wifiText);

    gfx->setTextColor(clockColor);
    gfx->setCursor(startX + wifiW + gap, 6);
    gfx->print(clockBuf);

    if (pageCount > 1) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%u/%u", (unsigned)(page + 1),
                 (unsigned)pageCount);
        gfx->setTextColor(COLOR_BUTTON_TEXT);
        gfx->setCursor(gfx->width() - 40, 6);
        gfx->print(buf);
    }
}

// Prints `name` starting at (x,y), breaking onto a new line whenever a
// chunk would exceed maxCharsPerLine characters (preferring to break at a
// space if there's one nearby), so long button names don't overflow.
static void printWrapped(Arduino_GFX *gfx, const char *name, int16_t x,
                          int16_t y, uint8_t textSize) {
    static const size_t maxCharsPerLine = 8;
    String s(name);
    int16_t lineHeight = 8 * textSize + 3;  // default font glyph + spacing

    size_t pos = 0;
    int16_t cursorY = y;
    while (pos < s.length()) {
        size_t remaining = s.length() - pos;
        size_t take = remaining;
        if (take > maxCharsPerLine) {
            take = maxCharsPerLine;
            int breakAt = s.lastIndexOf(' ', pos + take - 1);
            if (breakAt >= (int)pos) {
                take = (size_t)breakAt - pos;
            }
        }

        gfx->setCursor(x, cursorY);
        gfx->print(s.substring(pos, pos + take));

        pos += take;
        while (pos < s.length() && s[pos] == ' ') {
            ++pos;  // skip the space we broke on
        }
        cursorY += lineHeight;
    }
}

void OtpUi::drawButtons() {
    gfx->fillRect(0, 20, gfx->width(), gfx->height() - 20, COLOR_BG);

    bool highlightActive = highlightedIndex >= 0 && millis() < highlightUntilMs;
    for (uint8_t i = 0; i < buttonCount; ++i) {
        Button &b = buttons[i];
        bool highlighted =
            highlightActive && (long)b.itemIndex == highlightedIndex;
        gfx->fillRoundRect(b.x, b.y, b.w, b.h, 6,
                           highlighted ? COLOR_BUTTON_HIGHLIGHT : COLOR_BUTTON);

        gfx->setTextSize(b.textSize);
        gfx->setTextColor(COLOR_BUTTON_TEXT);
        printWrapped(gfx, itemName(b.itemIndex), b.x + 4, b.y + 4, b.textSize);
    }
    drawCountdowns();
}

// Repaints only the countdown bars, not the whole button (name text etc.):
// called on every periodic tick instead of drawButtons() to avoid the
// visible full-area wipe/redraw flicker a fillRect+redraw would cause.
// Static PINs have no time-based countdown, so they're skipped here.
void OtpUi::drawCountdowns() {
    time_t now = time(nullptr);
    for (uint8_t i = 0; i < buttonCount; ++i) {
        Button &b = buttons[i];
        if (!isOtpIndex(b.itemIndex)) {
            continue;
        }
        const OtpEntry &entry = settings().otp(b.itemIndex);
        uint32_t remaining = totpSecondsRemaining(entry, now);
        float fraction = (float)remaining / (float)entry.periodSeconds;
        int16_t barW = (int16_t)(fraction * (b.w - 4));
        uint16_t barColor = timerColorFor(remaining, entry.periodSeconds);
        gfx->fillRect(b.x + 2, b.y + b.h - 6, b.w - 4, 4, COLOR_TIMER_TRACK);
        gfx->fillRect(b.x + 2, b.y + b.h - 6, barW, 4, barColor);
    }
}

long OtpUi::buttonAt(int16_t x, int16_t y) const {
    for (uint8_t i = 0; i < buttonCount; ++i) {
        const Button &b = buttons[i];
        if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) {
            return (long)b.itemIndex;
        }
    }
    return -1;
}

void OtpUi::handleTap(size_t itemIndex) {
    String value;
    bool isOtp = isOtpIndex(itemIndex);
    if (isOtp) {
        value = totpGenerate(settings().otp(itemIndex), time(nullptr));
    } else {
        value = settings().staticPin(itemIndex - settings().otpCount()).value;
    }
    keyboard->typeString(value);
    if (settings().sendEnterAfterOtpEnabled()) {
        keyboard->pressEnter();
    }

    highlightedIndex = (long)itemIndex;
    highlightUntilMs = millis() + OTP_FEEDBACK_MS;
    drawButtons();
}

void OtpUi::enterFullscreen(size_t itemIndex) {
    state = STATE_FULLSCREEN;
    fullscreenIndex = (long)itemIndex;
    fullscreenCode = "";
    drawFullscreen(true);
}

void OtpUi::exitFullscreen() {
    state = STATE_LIST;
    fullscreenIndex = -1;
    drawStatusBar(wifiConnectedCached, wifiFailedCached, timeSyncedCached,
                  timeFailedCached);
    drawButtons();
    lastStatusBarMs = millis();
    lastUiRefreshMs = millis();
}

void OtpUi::drawFullscreen(bool force) {
    if (fullscreenIndex < 0) {
        return;
    }
    size_t idx = (size_t)fullscreenIndex;
    const char *name = itemName(idx);
    bool isOtp = isOtpIndex(idx);

    String code;
    uint32_t remaining = 0;
    uint32_t periodSeconds = 1;
    if (isOtp) {
        time_t now = time(nullptr);
        const OtpEntry &entry = settings().otp(idx);
        code = totpGenerate(entry, now);
        remaining = totpSecondsRemaining(entry, now);
        periodSeconds = entry.periodSeconds;
    } else {
        const StaticPinEntry &entry =
            settings().staticPin(idx - settings().otpCount());
        code = entry.showInPreview ? entry.value : "Hidden";
    }

    int16_t barY = gfx->height() - 20;
    int16_t barW = gfx->width() - 40;
    float fraction = (float)remaining / (float)periodSeconds;
    uint16_t barColor = timerColorFor(remaining, periodSeconds);

    if (!force && code == fullscreenCode) {
        // Only the countdown bar needs updating; avoids a full-screen flicker.
        if (isOtp) {
            gfx->fillRect(20, barY, barW, 8, COLOR_TIMER_TRACK);
            gfx->fillRect(20, barY, (int16_t)(fraction * barW), 8, barColor);
        }
        return;
    }
    fullscreenCode = code;

    gfx->fillScreen(COLOR_BG);

    int16_t x1, y1;
    uint16_t tw, th;

    gfx->setTextSize(2);
    gfx->setTextColor(COLOR_BUTTON_TEXT);
    gfx->getTextBounds(name, 0, 0, &x1, &y1, &tw, &th);
    gfx->setCursor((gfx->width() - tw) / 2, 20);
    gfx->print(name);

    gfx->setTextSize(4);
    gfx->getTextBounds(code, 0, 0, &x1, &y1, &tw, &th);
    gfx->setCursor((gfx->width() - tw) / 2, gfx->height() / 2 - th / 2);
    gfx->print(code);

    gfx->setTextSize(1);
    gfx->setTextColor(COLOR_HINT_TEXT);
    const char *hint = "Tap anywhere to close";
    gfx->getTextBounds(hint, 0, 0, &x1, &y1, &tw, &th);
    gfx->setCursor((gfx->width() - tw) / 2, gfx->height() - 34);
    gfx->print(hint);

    if (isOtp) {
        gfx->fillRect(20, barY, barW, 8, COLOR_TIMER_TRACK);
        gfx->fillRect(20, barY, (int16_t)(fraction * barW), 8, barColor);
    }
}

void OtpUi::enterScreensaver() {
    state = STATE_SCREENSAVER;
    lastUiRefreshMs = 0;  // force an immediate draw
    screensaver.reset(gfx);
}

void OtpUi::exitScreensaver() {
    state = STATE_LIST;
    // Don't re-stamp lastActivityMs with a fresh millis() here: it was already
    // set (from loop()'s single `now` snapshot) right before this is called.
    // Calling millis() again here could produce a slightly later timestamp
    // than `now`, and the unsigned "now - lastActivityMs" subtraction done
    // right after we return would then underflow and re-trigger the
    // screensaver instantly.
    // The screensaver painted over the whole screen, so a full redraw (not
    // just the lightweight countdown-bar tick) is needed to clear it.
    drawStatusBar(wifiConnectedCached, wifiFailedCached, timeSyncedCached,
                  timeFailedCached);
    drawButtons();
    lastStatusBarMs = millis();
    lastUiRefreshMs = millis();
}

void OtpUi::loop(bool wifiConnected, bool wifiFailed, bool timeSynced,
                  bool timeFailed) {
    unsigned long now = millis();
    wifiConnectedCached = wifiConnected;
    wifiFailedCached = wifiFailed;
    timeSyncedCached = timeSynced;
    timeFailedCached = timeFailed;

    if (now - lastTouchPollMs >= TOUCH_POLL_INTERVAL_MS) {
        lastTouchPollMs = now;
        int16_t tx, ty;
        bool pressed = touch->getPoint(tx, ty);
        if (pressed) {
            lastTouchX = tx;
            lastTouchY = ty;
        }

        if (pressed && !wasPressed) {
            // Press just started.
            lastActivityMs = now;
            pressStartMs = now;
            longPressFired = false;
            pressedIndex = -1;
            touchStartX = tx;
            touchStartY = ty;

            if (state == STATE_SCREENSAVER) {
                exitScreensaver();
            } else if (state == STATE_FULLSCREEN) {
                exitFullscreen();
            } else if (pageCount > 1 && ty > gfx->height() - 16) {
                if (tx < gfx->width() / 2) {
                    page = (page + pageCount - 1) % pageCount;
                } else {
                    page = (page + 1) % pageCount;
                }
                layoutPage();
                drawButtons();
            } else {
                pressedIndex = buttonAt(tx, ty);
            }
        } else if (pressed && wasPressed && state == STATE_LIST &&
                   pressedIndex >= 0 && !longPressFired &&
                   now - pressStartMs >= LONG_PRESS_MS) {
            longPressFired = true;
            enterFullscreen((size_t)pressedIndex);
        } else if (!pressed && wasPressed) {
            int16_t dy = lastTouchY - touchStartY;
            int16_t dx = lastTouchX - touchStartX;
            int16_t absDx = dx < 0 ? (int16_t)-dx : dx;
            bool swipeDown = state == STATE_LIST && !longPressFired &&
                              dy >= SWIPE_LOCK_MIN_DY && absDx < dy &&
                              now - pressStartMs <= SWIPE_LOCK_MAX_MS;
            // Released: fire a short tap only if it wasn't a long press or
            // swipe-down-to-lock gesture.
            if (swipeDown) {
                lockRequested = true;
            } else if (state == STATE_LIST && pressedIndex >= 0 &&
                       !longPressFired) {
                handleTap((size_t)pressedIndex);
            }
            pressedIndex = -1;
        }

        wasPressed = pressed;
    }

    if (state != STATE_SCREENSAVER &&
        now - lastActivityMs >= SCREEN_SAVER_TIMEOUT_MS) {
        enterScreensaver();
    }

    switch (state) {
        case STATE_SCREENSAVER:
            if (now - lastUiRefreshMs >= 1000) {
                lastUiRefreshMs = now;
                screensaver.draw(gfx, timeSynced);
            }
            break;

        case STATE_FULLSCREEN:
            if (now - lastUiRefreshMs >= UI_REFRESH_INTERVAL_MS) {
                lastUiRefreshMs = now;
                drawFullscreen(false);
            }
            break;


        case STATE_LIST:
        default:
            if (highlightedIndex >= 0 && now >= highlightUntilMs) {
                highlightedIndex = -1;
                drawButtons();
            }
            if (now - lastStatusBarMs >= 1000) {
                lastStatusBarMs = now;
                drawStatusBar(wifiConnected, wifiFailed, timeSynced, timeFailed);
            }
            if (now - lastUiRefreshMs >= UI_REFRESH_INTERVAL_MS) {
                lastUiRefreshMs = now;
                drawCountdowns();
            }
            break;
    }
}
