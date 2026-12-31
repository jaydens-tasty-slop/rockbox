/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "otpauth.h"
#include "otp_code.h"
#include "lib/ui/ui_utf8.h"

#define SCHEME "otpauth://"
#define MOST_COUNTER INT64_MAX

/* ---- pieces of text ---- */

/* Ends `text` at the separator and returns what follows, or NULL */
static char *split(char *text, char separator)
{
    char *found = rb->strchr(text, separator);

    if (found)
        *found++ = '\0';
    return found;
}

static int hex_value(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    c |= 0x20;
    return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

/* "%20" and the like, in place. What isn't a good one stays. */
static void decode_percents(char *text)
{
    char *to = text;

    while (*text) {
        int high = *text == '%' ? hex_value(text[1]) : -1;
        int low = high >= 0 ? hex_value(text[2]) : -1;
        char c = *text;

        if (low >= 0) {
            c = high << 4 | low;
            text += 2;
        }
        /* a line feed or a zero would break the name */
        *to++ = (unsigned char)c < ' ' ? ' ' : c;
        text++;
    }
    *to = '\0';
}

static void trim(char *text)
{
    int length = rb->strlen(text);

    while (length > 0 && (unsigned char)text[length - 1] <= ' ')
        text[--length] = '\0';
}

bool read_number(const char *text, uint64_t most, uint64_t *number)
{
    uint64_t value = 0;

    if (!*text)
        return false;
    for (; *text; text++) {
        int digit = *text - '0';

        if (digit < 0 || digit > 9 || value > (most - digit) / 10)
            return false;
        value = value * 10 + digit;
    }
    *number = value;
    return true;
}

void write_number(char text[NUMBER_TEXT], uint64_t number)
{
    int length = 1;

    for (uint64_t rest = number / 10; rest; rest /= 10)
        length++;
    text[length] = '\0';
    while (length > 0) {
        text[--length] = '0' + number % 10;
        number /= 10;
    }
}

/* Bytes give 2, 4, 5, 7 or 8 characters of every 8: with another number of
 * them one is missing */
static bool has_whole_length(const char *text)
{
    const unsigned whole = 1 << 0 | 1 << 2 | 1 << 4 | 1 << 5 | 1 << 7;
    int count = 0;

    for (; *text; text++)
        count += !rb->strchr(" \t\r\n-", *text);
    return whole >> count % 8 & 1;
}

bool account_set_secret(struct account *account, char *text)
{
    static uint8_t secret[SECRET_SIZE + 1];
    char *padding = split(text, '=');   /* only there to fill it up */
    int length;

    while (padding && (*padding == '=' || *padding == ' '))
        padding++;
    if ((padding && *padding) || !has_whole_length(text))
        return false;
    length = base32_decode(secret, sizeof(secret), (uint8_t *)text);
    if (length <= 0 || length > SECRET_SIZE)
        return false;
    memset(account->secret, 0, sizeof(account->secret));
    memcpy(account->secret, secret, length);
    account->secret_length = length;
    return true;
}

/* ---- the name ---- */

/* What isn't UTF-8 would show as nothing. false: all blank. */
static bool make_readable(char *text)
{
    bool is_blank = true;

    while (*text) {
        int size = ui_utf8_size(text, 4);

        if (size == 0) {
            *text = '?';
            size = 1;
        }
        is_blank &= *text == ' ';
        text += size;
    }
    return !is_blank;
}

/* The site comes first in the name, unless it is there already */
static void add_issuer(struct account *account, char *issuer)
{
    char name[NAME_SIZE * 2];

    if (!make_readable(issuer) || rb->strchr(account->name, ':'))
        return;
    rb->snprintf(name, sizeof(name), "%.*s:%s", NAME_SIZE, issuer,
                 account->name);
    ui_utf8_copy(account->name, name, NAME_SIZE);
}

/* ---- the parameters ---- */

struct parameters {
    char *secret, *issuer, *algorithm, *digits, *period, *counter;
    char *encoder;
    enum otpauth_result twice;  /* one that is there two times */
};

static void find_parameters(char *text, struct parameters *found)
{
    const struct {
        const char *name;
        char **value;
        enum otpauth_result twice;      /* which of the two is right? */
    } known[] = {
        { "secret", &found->secret, OTPAUTH_BAD_SECRET },
        { "issuer", &found->issuer, OTPAUTH_GOOD },
        { "algorithm", &found->algorithm, OTPAUTH_OTHER_ALGORITHM },
        { "digits", &found->digits, OTPAUTH_BAD_NUMBER },
        { "period", &found->period, OTPAUTH_BAD_NUMBER },
        { "counter", &found->counter, OTPAUTH_BAD_NUMBER },
        { "encoder", &found->encoder, OTPAUTH_UNKNOWN_TYPE },
    };

    while (text) {
        char *next = split(text, '&'), *value = split(text, '=');
        char *escape_end = rb->strrchr(text, ';');

        /* copied from a web page's source, "&" is "&amp;" or "&#38;" */
        if (escape_end)
            text = escape_end + 1;

        for (unsigned i = 0; value && i < ARRAYLEN(known); i++) {
            if (rb->strcasecmp(text, known[i].name))
                continue;
            if (*known[i].value && known[i].twice != OTPAUTH_GOOD)
                found->twice = known[i].twice;
            decode_percents(value);
            *known[i].value = value;
        }
        text = next;
    }
}

static bool is_sha1(const char *algorithm)
{
    return !rb->strcasecmp(algorithm, "SHA1") ||
           !rb->strcasecmp(algorithm, "SHA-1") ||
           !rb->strcasecmp(algorithm, "HmacSHA1");
}

/* A parameter for the other type is left alone */
static bool set_numbers(struct account *account,
                        const struct parameters *found)
{
    uint64_t digits = USUAL_DIGITS;
    uint64_t period = USUAL_PERIOD, counter = 0;

    if (found->digits && (!read_number(found->digits, MOST_DIGITS, &digits) ||
                          digits == 0))
        return false;
    if (account->is_timed && found->period &&
        (!read_number(found->period, MOST_PERIOD, &period) || period == 0))
        return false;
    if (!account->is_timed && found->counter &&
        !read_number(found->counter, MOST_COUNTER, &counter))
        return false;
    account->digits = digits;
    account->counter_or_period = account->is_timed ? period : counter;
    return true;
}

static enum otpauth_result use_parameters(struct account *account, char *text)
{
    struct parameters found = { NULL };

    find_parameters(text, &found);
    if (found.encoder)                  /* "steam" has letters for codes */
        return OTPAUTH_UNKNOWN_TYPE;
    if (found.algorithm && !is_sha1(found.algorithm))
        return OTPAUTH_OTHER_ALGORITHM;
    if (found.twice != OTPAUTH_GOOD)
        return found.twice;
    if (!found.secret || !account_set_secret(account, found.secret))
        return OTPAUTH_BAD_SECRET;
    if (!set_numbers(account, &found))
        return OTPAUTH_BAD_NUMBER;
    if (found.issuer)
        add_issuer(account, found.issuer);
    return OTPAUTH_GOOD;
}

/* ---- the line ---- */

static bool has_another(const char *text)
{
    for (; *text; text++)
        if (!rb->strncasecmp(text, SCHEME, sizeof(SCHEME) - 1))
            return true;
    return false;
}

enum otpauth_result otpauth_read(char *line, struct account *account)
{
    char *name, *parameters;

    memset(account, 0, sizeof(*account));
    while (*line == ' ' || *line == '\t')
        line++;
    trim(line);
    if (rb->strncasecmp(line, SCHEME, sizeof(SCHEME) - 1))
        return OTPAUTH_NOT_ONE;

    line += sizeof(SCHEME) - 1;
    if (has_another(line))
        return OTPAUTH_TWO_ON_LINE;
    name = split(line, '/');
    if (!rb->strcasecmp(line, "totp"))
        account->is_timed = 1;
    else if (rb->strcasecmp(line, "hotp"))
        return OTPAUTH_UNKNOWN_TYPE;

    if (!name)
        return OTPAUTH_NO_NAME;
    parameters = split(name, '?');
    decode_percents(name);
    if (!make_readable(name))
        return OTPAUTH_NO_NAME;
    ui_utf8_copy(account->name, name, NAME_SIZE);
    return use_parameters(account, parameters);
}
