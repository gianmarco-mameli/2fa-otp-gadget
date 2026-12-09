#pragma once
#include <Arduino.h>
#include "secrets_types.h"

// Computes the current TOTP code (RFC 6238, HMAC-SHA1) for the given entry
// using the given UNIX time (UTC seconds). Returns a zero-padded numeric
// string with `entry.digits` characters.
String totpGenerate(const OtpEntry &entry, time_t unixTimeUtc);

// Seconds remaining until the current code for this entry expires.
uint32_t totpSecondsRemaining(const OtpEntry &entry, time_t unixTimeUtc);
