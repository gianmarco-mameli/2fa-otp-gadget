#include "display_driver.h"
#include "config.h"
#include "debug_log.h"
#include "settings.h"

#if BOARD_EPAPER
#include <SPI.h>
#include <GxEPD2_BW.h>
#include <canvas/Arduino_Canvas_Mono.h>

static Arduino_Canvas_Mono canvas(LCD_WIDTH, LCD_HEIGHT, nullptr);
static GxEPD2_BW<GxEPD2_154_GDEY0154D67, GxEPD2_154_GDEY0154D67::HEIGHT> panel(
    GxEPD2_154_GDEY0154D67(11, 10, 9, 8));
static uint8_t lastFrame[LCD_WIDTH * LCD_HEIGHT / 8];
static bool presented = false;
static unsigned long lastPresentMs = 0;
static unsigned partialUpdates = 0;

Arduino_GFX *displayInit() {
    pinMode(6, OUTPUT);
    digitalWrite(6, LOW);
    SPI.begin(12, -1, 13, 11);
    panel.init(0, true, 2, false);
    if (!canvas.begin()) {
        Serial.println("[Display] Unable to allocate e-paper framebuffer");
        return nullptr;
    }
    canvas.setRotation(settings().rotation());
    canvas.fillScreen(COLOR_BG_HEX);
    return &canvas;
}

void displayPresent(bool force) {
    uint8_t *frame = canvas.getFramebuffer();
    if (!frame || (presented && memcmp(frame, lastFrame, sizeof(lastFrame)) == 0)) {
        return;
    }
    if (!force && presented && millis() - lastPresentMs < 350) {
        return;
    }
    bool full = force || !presented || partialUpdates >= 20;
    if (full) {
        panel.setFullWindow();
    } else {
        panel.setPartialWindow(0, 0, LCD_WIDTH, LCD_HEIGHT);
    }
    panel.firstPage();
    do {
        panel.fillScreen(GxEPD_WHITE);
        panel.drawInvertedBitmap(0, 0, frame, LCD_WIDTH, LCD_HEIGHT, GxEPD_BLACK);
    } while (panel.nextPage());
    // Future updates use the panel's partial waveform, periodically returning
    // to a full refresh to limit ghosting.
    if (full) {
        partialUpdates = 0;
    } else {
        ++partialUpdates;
    }
    memcpy(lastFrame, frame, sizeof(lastFrame));
    presented = true;
    lastPresentMs = millis();
}

void displayPrepareShutdown() {
    canvas.fillScreen(0xffff);
    presented = false;
    displayPresent(true);
    panel.hibernate();
    digitalWrite(6, HIGH);
}
#else
static void configureWavesharePanel(Arduino_DataBus *bus) {
    static const uint8_t operations[] = {
        BEGIN_WRITE,
        WRITE_COMMAND_8, 0x11,
        END_WRITE,
        DELAY, 120,
        BEGIN_WRITE,
        WRITE_C8_D16, 0xDF, 0x98, 0x53,
        WRITE_C8_D8, 0xB2, 0x23,
        WRITE_COMMAND_8, 0xB7,
        WRITE_BYTES, 4, 0x00, 0x47, 0x00, 0x6F,
        WRITE_COMMAND_8, 0xBB,
        WRITE_BYTES, 6, 0x1C, 0x1A, 0x55, 0x73, 0x63, 0xF0,
        WRITE_C8_D16, 0xC0, 0x44, 0xA4,
        WRITE_C8_D8, 0xC1, 0x16,
        WRITE_COMMAND_8, 0xC3,
        WRITE_BYTES, 8, 0x7D, 0x07, 0x14, 0x06, 0xCF, 0x71, 0x72, 0x77,
        WRITE_COMMAND_8, 0xC4,
        WRITE_BYTES, 12, 0x00, 0x00, 0xA0, 0x79, 0x0B, 0x0A, 0x16, 0x79,
        0x0B, 0x0A, 0x16, 0x82,
        WRITE_COMMAND_8, 0xC8,
        WRITE_BYTES, 32, 0x3F, 0x32, 0x29, 0x29, 0x27, 0x2B, 0x27, 0x28,
        0x28, 0x26, 0x25, 0x17, 0x12, 0x0D, 0x04, 0x00, 0x3F, 0x32, 0x29,
        0x29, 0x27, 0x2B, 0x27, 0x28, 0x28, 0x26, 0x25, 0x17, 0x12, 0x0D,
        0x04, 0x00,
        WRITE_COMMAND_8, 0xD0,
        WRITE_BYTES, 5, 0x04, 0x06, 0x6B, 0x0F, 0x00,
        WRITE_C8_D16, 0xD7, 0x00, 0x30,
        WRITE_C8_D8, 0xE6, 0x14,
        WRITE_C8_D8, 0xDE, 0x01,
        WRITE_COMMAND_8, 0xB7,
        WRITE_BYTES, 5, 0x03, 0x13, 0xEF, 0x35, 0x35,
        WRITE_COMMAND_8, 0xC1,
        WRITE_BYTES, 3, 0x14, 0x15, 0xC0,
        WRITE_C8_D16, 0xC2, 0x06, 0x3A,
        WRITE_C8_D16, 0xC4, 0x72, 0x12,
        WRITE_C8_D8, 0xBE, 0x00,
        WRITE_C8_D8, 0xDE, 0x02,
        WRITE_COMMAND_8, 0xE5,
        WRITE_BYTES, 3, 0x00, 0x02, 0x00,
        WRITE_COMMAND_8, 0xE5,
        WRITE_BYTES, 3, 0x01, 0x02, 0x00,
        WRITE_C8_D8, 0xDE, 0x00,
        WRITE_C8_D8, 0x35, 0x00,
        WRITE_C8_D8, 0x3A, 0x05,
        WRITE_COMMAND_8, 0x2A,
        WRITE_BYTES, 4, 0x00, 0x22, 0x00, 0xCD,
        WRITE_COMMAND_8, 0x2B,
        WRITE_BYTES, 4, 0x00, 0x00, 0x01, 0x3F,
        WRITE_C8_D8, 0xDE, 0x02,
        WRITE_COMMAND_8, 0xE5,
        WRITE_BYTES, 3, 0x00, 0x02, 0x00,
        WRITE_C8_D8, 0xDE, 0x00,
        WRITE_C8_D8, 0x36, 0x00,
        WRITE_COMMAND_8, 0x21,
        END_WRITE,
        DELAY, 10,
        BEGIN_WRITE,
        WRITE_COMMAND_8, 0x29,
        END_WRITE,
    };

    bus->batchOperation(operations, sizeof(operations));
}

Arduino_GFX *displayInit() {
    Arduino_DataBus *bus =
        new Arduino_ESP32SPI(LCD_DC, LCD_CS, LCD_SCK, LCD_MOSI);

    Arduino_GFX *gfx = new Arduino_ST7789(
        bus, LCD_RST, 0 /* native rotation, we rotate via setRotation() */,
        LCD_IPS, LCD_WIDTH, LCD_HEIGHT, LCD_COL_OFFSET1,
        LCD_ROW_OFFSET1, LCD_COL_OFFSET2, LCD_ROW_OFFSET2);

    pinMode(LCD_RST, OUTPUT);
    pinMode(LCD_BL, OUTPUT);
    digitalWrite(LCD_BL, LOW);

    // Arduino_ST7789::begin() owns the LCD reset pulse on GPIO40.
    dbgPrint("[Display] gfx->begin()...");
    bool ok = gfx->begin();
    dbgPrintf("[Display] gfx->begin() returned %d\n", ok ? 1 : 0);
    configureWavesharePanel(bus);

    uint8_t brightness = settings().brightness();
    ledcSetup(0, 5000, 10);
    ledcAttachPin(LCD_BL, 0);
    ledcWrite(0, (1023UL * brightness) / 100);

    gfx->setRotation(settings().rotation());
    gfx->fillScreen(BLACK);
    dbgPrint("[Display] Init sequence complete");

    return gfx;
}

void displayPresent(bool) {}
void displayPrepareShutdown() {}
#endif
