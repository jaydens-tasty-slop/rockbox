/* SPDX-License-Identifier: GPL-2.0-or-later */
/* An account from a line of text:
 *
 *     otpauth://totp/Name?secret=BASE32&issuer=Site&digits=6&period=30
 *     otpauth://hotp/Name?secret=BASE32&counter=0
 */
#ifndef AUTHENTICATOR_OTPAUTH_H
#define AUTHENTICATOR_OTPAUTH_H

#include "accounts.h"

enum otpauth_result {
    OTPAUTH_GOOD,
    OTPAUTH_NOT_ONE,            /* the line is something else */
    OTPAUTH_UNKNOWN_TYPE,
    OTPAUTH_NO_NAME,
    OTPAUTH_BAD_SECRET,         /* none, two, or not base32 */
    OTPAUTH_BAD_NUMBER,
    OTPAUTH_TWO_ON_LINE,
    OTPAUTH_OTHER_ALGORITHM,    /* its codes would be wrong */
};

/* Takes the line apart */
enum otpauth_result otpauth_read(char *line, struct account *account);

/* A secret as people write it, with or without spaces and "=" at the end.
 * false: it isn't one, or a part is missing; the account is as it was. */
bool account_set_secret(struct account *account, char *text);
/* Digits only, at most `most`. false: *number is as it was */
bool read_number(const char *text, uint64_t most, uint64_t *number);
/* snprintf() has no "%llu" on players with little memory */
#define NUMBER_TEXT 21
void write_number(char text[NUMBER_TEXT], uint64_t number);

#endif
