#pragma once
#include <stddef.h>
#include <stdint.h>

// Decodes a Base32 (RFC 4648) string into `output`, writing at most
// `outputMaxLen` bytes. Returns the number of bytes decoded.
size_t base32Decode(const char *input, uint8_t *output, size_t outputMaxLen);
