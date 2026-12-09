#include "totp.h"
#include "base32.h"
#include <mbedtls/md.h>

static uint32_t truncatedHash(const uint8_t *digest, size_t digestLen) {
    uint8_t offset = digest[digestLen - 1] & 0x0F;
    uint32_t binary = ((uint32_t)(digest[offset] & 0x7F) << 24) |
                       ((uint32_t)digest[offset + 1] << 16) |
                       ((uint32_t)digest[offset + 2] << 8) |
                       ((uint32_t)digest[offset + 3]);
    return binary;
}

static uint32_t pow10(uint8_t exponent) {
    uint32_t result = 1;
    for (uint8_t i = 0; i < exponent; ++i) {
        result *= 10;
    }
    return result;
}

// Guesses the HMAC algorithm from the decoded secret's byte length, following
// the RFC 4226/6238 recommended key sizes (== the algorithm's digest size)
// that virtually every TOTP issuer's secret generator follows: 20 bytes for
// SHA1, 32 for SHA256, 64 for SHA512.
static mbedtls_md_type_t detectAlgorithm(size_t keyLen) {
    if (keyLen > 32) {
        return MBEDTLS_MD_SHA512;
    }
    if (keyLen > 20) {
        return MBEDTLS_MD_SHA256;
    }
    return MBEDTLS_MD_SHA1;
}

String totpGenerate(const OtpEntry &entry, time_t unixTimeUtc) {
    uint8_t key[64];
    size_t keyLen = base32Decode(entry.base32Secret, key, sizeof(key));
    if (keyLen == 0) {
        return String("ERROR");
    }

    uint64_t counter = (uint64_t)unixTimeUtc / (uint64_t)entry.periodSeconds;
    uint8_t counterBytes[8];
    for (int i = 7; i >= 0; --i) {
        counterBytes[i] = (uint8_t)(counter & 0xFF);
        counter >>= 8;
    }

    mbedtls_md_type_t mdType;
    switch (entry.algorithm) {
        case OTP_ALG_SHA1:
            mdType = MBEDTLS_MD_SHA1;
            break;
        case OTP_ALG_SHA256:
            mdType = MBEDTLS_MD_SHA256;
            break;
        case OTP_ALG_SHA512:
            mdType = MBEDTLS_MD_SHA512;
            break;
        default:  // OTP_ALG_AUTO
            mdType = detectAlgorithm(keyLen);
            break;
    }
    const mbedtls_md_info_t *mdInfo = mbedtls_md_info_from_type(mdType);
    size_t digestLen = mbedtls_md_get_size(mdInfo);

    uint8_t digest[64];  // large enough for SHA1/SHA256/SHA512
    mbedtls_md_context_t ctx;
    mbedtls_md_init(&ctx);
    mbedtls_md_setup(&ctx, mdInfo, 1 /* HMAC */);
    mbedtls_md_hmac_starts(&ctx, key, keyLen);
    mbedtls_md_hmac_update(&ctx, counterBytes, sizeof(counterBytes));
    mbedtls_md_hmac_finish(&ctx, digest);
    mbedtls_md_free(&ctx);

    uint32_t binary = truncatedHash(digest, digestLen);
    uint32_t otp = binary % pow10(entry.digits);

    char buf[16];
    snprintf(buf, sizeof(buf), "%0*lu", entry.digits, (unsigned long)otp);
    return String(buf);
}

uint32_t totpSecondsRemaining(const OtpEntry &entry, time_t unixTimeUtc) {
    uint32_t elapsed = (uint32_t)(unixTimeUtc % entry.periodSeconds);
    return entry.periodSeconds - elapsed;
}
