#pragma once
#include <Arduino.h>

// Portal mode initializes bond management without advertising or pairing.
void bleKeyboardBegin(bool advertise = true);
bool bleKeyboardReady();
// True only when the authenticated host has enabled HID notifications.
bool bleKeyboardInputReady();
bool bleKeyboardEnabled();
bool bleKeyboardSetEnabled(bool enabled, String &error);
bool bleKeyboardStartPairing(String &error);
// Empty when disconnected or the host does not expose a GAP Device Name.
String bleKeyboardPeerName();
bool bleKeyboardWrite(uint8_t character);
// -1 when no passkey is awaiting display.
int32_t bleKeyboardPasskey();
void bleKeyboardSetPairingAllowed(bool allowed);
void bleKeyboardUpdateBattery();
