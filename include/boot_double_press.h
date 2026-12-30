#pragma once
#include <stdint.h>

class BootDoublePress {
   public:
    void reset(bool pressed, uint32_t now) {
        down = pressed;
        lastEdge = now;
        firstPending = false;
        pending = false;
    }

    void edge(bool pressed, uint32_t now) {
        if (pressed == down || uint32_t(now - lastEdge) < 25) return;
        down = pressed;
        lastEdge = now;
        if (!pressed) return;
        if (firstPending && uint32_t(now - firstPress) <= 700) {
            pending = true;
            firstPending = false;
        } else {
            firstPress = now;
            firstPending = true;
        }
    }

    bool consume() {
        bool result = pending;
        pending = false;
        return result;
    }

   private:
    uint32_t lastEdge = 0, firstPress = 0;
    bool down = false, firstPending = false, pending = false;
};
