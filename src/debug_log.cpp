#include "debug_log.h"
#include "settings.h"

void dbgPrint(const char *msg) {
    if (!msg) return;
    if (!settings().serialDebugEnabled()) return;
    size_t len = strlen(msg);
    if (Serial && Serial.availableForWrite() >= (int)len) {
        Serial.print(msg);
    }
}

void dbgPrintf(const char *fmt, ...) {
    if (!fmt) return;
    if (!settings().serialDebugEnabled()) return;
    // format into a local buffer
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    int needed = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    if (needed <= 0) return;
    // If output doesn't fit buffer, truncate
    size_t outLen = (needed < (int)sizeof(buf)) ? (size_t)needed : (sizeof(buf) - 1);

    if (Serial && Serial.availableForWrite() >= (int)outLen) {
        Serial.write((const uint8_t *)buf, outLen);
    }
}

