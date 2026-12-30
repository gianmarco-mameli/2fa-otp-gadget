#include "ble_keymap.h"
#include <string.h>

bool bleKeyForCharacter(uint8_t c, uint8_t &key, uint8_t &modifiers) {
    modifiers = 0;
    if (c >= 'a' && c <= 'z') key = 4 + c - 'a';
    else if (c >= 'A' && c <= 'Z') { key = 4 + c - 'A'; modifiers = 2; }
    else if (c >= '1' && c <= '9') key = 0x1e + c - '1';
    else if (c == '0') key = 0x27;
    else if (c == ' ') key = 0x2c;
    else if (c == '\n' || c == '\r' || c == 0xb0) key = 0x28;
    else if (c == '\t') key = 0x2b;
    else {
        const char *numbers = "!@#$%^&*()";
        const char *plain = "-=[]\\;'`,./";
        const char *shifted = "_+{}|:\"~<>?";
        const uint8_t usages[] = {0x2d, 0x2e, 0x2f, 0x30, 0x31, 0x33,
                                  0x34, 0x35, 0x36, 0x37, 0x38};
        const char *p = strchr(numbers, c);
        if (c && p) {
            key = 0x1e + (p - numbers);
            modifiers = 2;
        } else if (c && (p = strchr(plain, c))) {
            key = usages[p - plain];
        } else if (c && (p = strchr(shifted, c))) {
            key = usages[p - shifted];
            modifiers = 2;
        } else {
            return false;
        }
    }
    return true;
}
