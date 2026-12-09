#pragma once
#include <Arduino.h>
#include <stddef.h>

// Shared data types for secrets.h. This header itself contains no secrets
// and is safe to commit.

struct WifiCredential {
    const char *ssid;
    const char *password;
};

enum OtpAlgorithm : uint8_t {
    // Guess from the decoded secret's byte length (20 -> SHA1, 32 -> SHA256,
    // 64 -> SHA512), following the RFC 4226/6238 recommended key sizes that
    // virtually every TOTP issuer follows. Only override this if a code
    // still doesn't match.
    OTP_ALG_AUTO = 0,
    OTP_ALG_SHA1 = 1,
    OTP_ALG_SHA256 = 2,
    OTP_ALG_SHA512 = 3,
};

struct OtpEntry {
    const char *name;          // Display name shown on the touchscreen button
    const char *base32Secret;  // Base32 (RFC 4648) TOTP/HOTP seed, no spaces
    uint8_t digits;            // Number of digits to generate, e.g. 6 or 8
    uint32_t periodSeconds;    // TOTP time step in seconds, e.g. 30 or 86310
    OtpAlgorithm algorithm;    // usually leave as OTP_ALG_AUTO

        OtpEntry()
                : name(""), base32Secret(""), digits(6), periodSeconds(30),
                    algorithm(OTP_ALG_AUTO) {}

    OtpEntry(const char *name_, const char *base32Secret_, uint8_t digits_,
             uint32_t periodSeconds_, OtpAlgorithm algorithm_ = OTP_ALG_AUTO)
        : name(name_),
          base32Secret(base32Secret_),
          digits(digits_),
          periodSeconds(periodSeconds_),
          algorithm(algorithm_) {}
};

// A fixed PIN/passcode typed as-is via USB HID - no time-based code
// generation, unlike OtpEntry.
struct StaticPinEntry {
    const char *name;      // Display name shown on the touchscreen button
    const char *value;     // Typed exactly as given, e.g. a numeric door code
    bool showInPreview;    // Show value in fullscreen preview; false shows Hidden

    StaticPinEntry() : name(""), value(""), showInPreview(true) {}

    StaticPinEntry(const char *name_, const char *value_,
                   bool showInPreview_ = true)
        : name(name_), value(value_), showInPreview(showInPreview_) {}
};
