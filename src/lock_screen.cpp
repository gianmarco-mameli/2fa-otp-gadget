#include "lock_screen.h"
#include "config.h"
#include "debug_log.h"
#include "settings.h"
#include "display_driver.h"
#include "board_power.h"

static const uint16_t COLOR_BG = COLOR_BG_HEX;
static const uint16_t COLOR_KEY = COLOR_LOCK_KEY_HEX;
static const uint16_t COLOR_KEY_TEXT = COLOR_BUTTON_TEXT_HEX;
static const uint16_t COLOR_DOT_EMPTY = COLOR_LOCK_DOT_EMPTY_HEX;
static const uint16_t COLOR_DOT_FILLED = COLOR_LOCK_DOT_FILLED_HEX;
static const uint16_t COLOR_ERROR = COLOR_LOCK_ERROR_HEX;

void LockScreen::layoutKeys() {
    static const char labels[12] = {'1', '2', '3', '4', '5', '6',
                                     '7', '8', '9', 'C', '0', '<'};
    int16_t areaX = BOARD_EPAPER ? 4 : 136;
    int16_t areaY = BOARD_EPAPER ? 64 : 4;
    int16_t areaW = gfx->width() - areaX - 4;
    int16_t areaH = gfx->height() - areaY - 4;
    int16_t cols = 3, rows = 4, gap = 4;
    int16_t cellW = (areaW - gap * (cols - 1)) / cols;
    int16_t cellH = (areaH - gap * (rows - 1)) / rows;

    for (int i = 0; i < 12; ++i) {
        int16_t col = i % cols;
        int16_t row = i / cols;
        keys[i].x = areaX + col * (cellW + gap);
        keys[i].y = areaY + row * (cellH + gap);
        keys[i].w = cellW;
        keys[i].h = cellH;
        keys[i].label = labels[i];
    }
}

void LockScreen::draw(const char *message) {
    gfx->fillScreen(COLOR_BG);

    gfx->setTextSize(2);
    gfx->setTextColor(BOARD_EPAPER ? COLOR_ERROR : COLOR_KEY_TEXT);
    gfx->setCursor(8, BOARD_EPAPER ? 4 : 8);
    if (BOARD_EPAPER) {
        gfx->print("Enter Passcode");
    } else {
        gfx->print("Enter");
        gfx->setCursor(8, 28);
        gfx->print("Passcode");
    }

    for (int i = 0; i < 4; ++i) {
        int16_t cx = 20 + i * 24;
        int16_t cy = BOARD_EPAPER ? 38 : 64;
        bool filled = i < (int)entered.length();
        gfx->fillCircle(cx, cy, 8, filled ? COLOR_DOT_FILLED : COLOR_DOT_EMPTY);
#if BOARD_EPAPER
        gfx->drawCircle(cx, cy, 8, COLOR_DOT_FILLED);
#endif
    }

    if (message) {
        gfx->setTextSize(1);
        gfx->setTextColor(COLOR_ERROR);
        gfx->setCursor(BOARD_EPAPER ? 106 : 8, BOARD_EPAPER ? 38 : 80);
        gfx->print(message);
    }

    for (int i = 0; i < 12; ++i) {
        Key &k = keys[i];
        gfx->fillRoundRect(k.x, k.y, k.w, k.h, 4, COLOR_KEY);

        char buf[2] = {k.label, 0};
        int16_t x1, y1;
        uint16_t tw, th;
        gfx->setTextSize(2);
        gfx->setTextColor(COLOR_KEY_TEXT);
        gfx->getTextBounds(buf, 0, 0, &x1, &y1, &tw, &th);
        gfx->setCursor(k.x + (k.w - tw) / 2, k.y + (k.h - th) / 2);
        gfx->print(buf);
    }
}

const LockScreen::Key *LockScreen::keyAt(int16_t x, int16_t y) const {
    for (int i = 0; i < 12; ++i) {
        const Key &k = keys[i];
        if (x >= k.x && x < k.x + k.w && y >= k.y && y < k.y + k.h) {
            return &k;
        }
    }
    return nullptr;
}

void LockScreen::requireUnlock(Arduino_GFX *gfxIn, TouchDriver *touchIn,
                                bool timeSynced, bool startWithScreensaver) {
    gfx = gfxIn;
    touch = touchIn;

    if (settings().lockPasscode()[0] == '\0') {
        return;  // lock screen disabled
    }

    layoutKeys();
    entered = "";
    screensaverActive = startWithScreensaver;
    if (screensaverActive) {
        screensaver.reset(gfx);
        screensaver.draw(gfx, timeSynced);
    } else {
        draw(nullptr);
    }

    bool wasPressed = startWithScreensaver;
    unsigned long backoffUntilMs = 0;
    unsigned long lastActivityMs = millis();
    unsigned long lastScreensaverDrawMs = millis();

    while (true) {
        if (boardPowerPoll(gfx)) {
            entered = "";
            screensaverActive = true;
            screensaver.reset(gfx);
            screensaver.draw(gfx, timeSynced);
            lastScreensaverDrawMs = millis();
            lastActivityMs = millis();
            wasPressed = true;
        }
        displayPresent();
        int16_t tx, ty;
        bool pressed = touch->getPoint(tx, ty);

        if (pressed && !wasPressed) {
            lastActivityMs = millis();

            if (screensaverActive) {
                // Just wake up; this tap doesn't count as a keypress.
                screensaverActive = false;
                draw(nullptr);
            } else if (millis() >= backoffUntilMs) {
                const Key *k = keyAt(tx, ty);
                if (k) {
                    if (k->label == 'C') {
                        entered = "";
                        draw(nullptr);
                    } else if (k->label == '<') {
                        if (entered.length() > 0) {
                            entered.remove(entered.length() - 1);
                        }
                        draw(nullptr);
                    } else if (entered.length() < 4) {
                        entered += k->label;
                        draw(nullptr);

                        if (entered.length() == 4) {
                            delay(150);  // let the 4th dot render before judging
                            if (entered == settings().lockPasscode()) {
                                return;  // unlocked
                            }
                            failCount++;
                            dbgPrintf("[LockScreen] Wrong passcode entered (attempt %d)\n", failCount);
                            entered = "";
                            if (failCount >= LOCK_BACKOFF_AFTER_ATTEMPTS) {
                                backoffUntilMs = millis() + LOCK_BACKOFF_MS;
                                draw("Wrong passcode, wait...");
                            } else {
                                draw("Wrong passcode");
                            }
                        }
                    }
                }
            }
        }

        if (!screensaverActive &&
            millis() - lastActivityMs >= SCREEN_SAVER_TIMEOUT_MS) {
            screensaverActive = true;
            screensaver.reset(gfx);
            screensaver.draw(gfx, timeSynced);
            lastScreensaverDrawMs = millis();
        }

        if (screensaverActive && millis() - lastScreensaverDrawMs >=
                                     SCREENSAVER_UPDATE_INTERVAL_MS) {
            lastScreensaverDrawMs = millis();
            screensaver.draw(gfx, timeSynced);
        }

        wasPressed = pressed;
        delay(TOUCH_POLL_INTERVAL_MS);
    }
}
