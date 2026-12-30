#include "screensaver.h"
#include <time.h>
#include "config.h"

static const uint16_t COLOR_BG = COLOR_BG_HEX;
static const uint16_t COLOR_TEXT = COLOR_SCREENSAVER_TEXT_HEX;

void Screensaver::reset(Arduino_GFX *) {
    positionValid = false;
}

void Screensaver::draw(Arduino_GFX *gfx, bool timeSynced) {
    char buf[6] = "--:--";
    if (timeSynced) {
        time_t now = time(nullptr);
        struct tm tmNow;
        localtime_r(&now, &tmNow);
        snprintf(buf, sizeof(buf), "%02d:%02d", tmNow.tm_hour, tmNow.tm_min);
    }

    gfx->setTextSize(3);
    int16_t x1, y1;
    uint16_t tw, th;
    gfx->getTextBounds(buf, 0, 0, &x1, &y1, &tw, &th);

    int16_t maxX = max(0, gfx->width() - (int16_t)tw);
    int16_t maxY = max(0, gfx->height() - (int16_t)th);
    unsigned long now = millis();
    if (!positionValid || now - lastPositionMs >= SCREENSAVER_UPDATE_INTERVAL_MS) {
        int16_t nextX = random(0, maxX + 1);
        int16_t nextY = random(0, maxY + 1);
        if (positionValid && nextX == x && nextY == y) {
            if (maxX > 0) nextX = (nextX + 1) % (maxX + 1);
            else if (maxY > 0) nextY = (nextY + 1) % (maxY + 1);
        }
        x = nextX;
        y = nextY;
        lastPositionMs = now;
        positionValid = true;
    }
    x = min(x, maxX);
    y = min(y, maxY);

    gfx->fillScreen(COLOR_BG);
    gfx->setTextColor(COLOR_TEXT);
    gfx->setCursor(x, y);
    gfx->print(buf);
}
