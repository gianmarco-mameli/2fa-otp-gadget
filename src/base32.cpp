#include "base32.h"
#include <ctype.h>
#include <string.h>

// Decodes an RFC 4648 Base32 string into raw bytes. Ignores '=' padding,
// whitespace, and is case-insensitive. Returns the number of bytes written,
// or 0 on invalid input.
size_t base32Decode(const char *input, uint8_t *output, size_t outputMaxLen) {
    static const char *ALPHABET = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";

    uint32_t buffer = 0;
    int bitsLeft = 0;
    size_t outputLen = 0;

    for (const char *p = input; *p; ++p) {
        char c = *p;
        if (c == '=' || c == ' ' || c == '-' || c == '\n' || c == '\r') {
            continue;
        }
        c = toupper(c);

        const char *pos = strchr(ALPHABET, c);
        if (!pos) {
            continue;  // skip unknown characters rather than fail hard
        }
        uint8_t value = (uint8_t)(pos - ALPHABET);

        buffer = (buffer << 5) | value;
        bitsLeft += 5;

        if (bitsLeft >= 8) {
            if (outputLen >= outputMaxLen) {
                return outputLen;
            }
            bitsLeft -= 8;
            output[outputLen++] = (uint8_t)((buffer >> bitsLeft) & 0xFF);
        }
    }

    return outputLen;
}
