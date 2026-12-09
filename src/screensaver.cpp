#include "screensaver.h"
#include <time.h>
#include "config.h"

static const uint16_t COLOR_BG = COLOR_BG_HEX;
static const uint16_t COLOR_TEXT = COLOR_SCREENSAVER_TEXT_HEX;

void Screensaver::reset(Arduino_GFX *gfx) {
    x = gfx->width() / 2;
    y = gfx->height() / 2;
    vx = (random(0, 2) == 0 ? -1 : 1) * random(8, 17);
    vy = (random(0, 2) == 0 ? -1 : 1) * random(8, 17);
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

    // Move and bounce off the screen edges, DVD-logo style.
    x += vx;
    y += vy;
    if (x <= 0) {
        x = 0;
        vx = -vx;
    } else if (x + (int16_t)tw >= gfx->width()) {
        x = gfx->width() - tw;
        vx = -vx;
    }
    if (y <= 0) {
        y = 0;
        vy = -vy;
    } else if (y + (int16_t)th >= gfx->height()) {
        y = gfx->height() - th;
        vy = -vy;
    }

    gfx->fillScreen(COLOR_BG);
    gfx->setTextColor(COLOR_TEXT);
    gfx->setCursor(x, y);
    gfx->print(buf);
}
