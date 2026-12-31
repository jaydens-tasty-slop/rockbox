/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The sums behind the codes: RFC 4226 (a code from a counter), which RFC 6238
 * uses with the time, and the base32 text that secrets are written in. */
#ifndef AUTHENTICATOR_OTP_CODE_H
#define AUTHENTICATOR_OTP_CODE_H

#include "plugin.h"

/* `digits` is 1 to 9. -1: it failed */
int hotp_code(const uint8_t *secret, size_t secret_length, uint64_t counter,
              int digits);

/* Returns the number of bytes, or -1 for a character that isn't base32.
 * Spaces and dashes are skipped. */
int base32_decode(uint8_t *result, int bufSize, const uint8_t *encoded);
/* Returns the number of characters */
int base32_encode(const uint8_t *data, int length, uint8_t *result,
                  int bufSize);

#endif
