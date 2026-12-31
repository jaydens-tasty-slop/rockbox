/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <stdint.h>
#include "maths.h"
#include "number.h"

#define MAX_PARSED_DIGITS   18          /* what fits in 64 bits */
#define MAX_EXPONENT        400         /* beyond is zero or infinite anyway */
#define LARGEST_PLAIN       1e15
#define MAX_LEADING_ZEROS   6           /* 0.00000012, then 1.2E-8 */

/* ---- from text ---- */

struct reader { const char *next, *end; };

static bool next_is_digit(const struct reader *reader)
{
    return reader->next < reader->end && *reader->next >= '0' &&
           *reader->next <= '9';
}

static bool next_is(struct reader *reader, char wanted)
{
    if (reader->next == reader->end || *reader->next != wanted)
        return false;
    reader->next++;
    return true;
}

struct mantissa { uint64_t value; int digits, dropped; };

/* Returns how many digits there were */
static int read_digits(struct reader *reader, struct mantissa *mantissa)
{
    int count = 0;

    for (; next_is_digit(reader); reader->next++, count++) {
        if (mantissa->digits < MAX_PARSED_DIGITS) {
            mantissa->value = mantissa->value * 10 + (*reader->next - '0');
            if (mantissa->value != 0)
                mantissa->digits++;
        } else
            mantissa->dropped++;
    }
    return count;
}

static bool read_exponent(struct reader *reader, int *exponent)
{
    bool negative = next_is(reader, '-');

    if (!next_is_digit(reader))
        return false;
    for (; next_is_digit(reader); reader->next++)
        if (*exponent < MAX_EXPONENT)
            *exponent = *exponent * 10 + (*reader->next - '0');
    if (negative)
        *exponent = -*exponent;
    return true;
}

/* x * 10^exponent, in steps that stay within a double's range */
static double scale(double x, int exponent)
{
    while (exponent > 300) {
        x *= 1e300;
        exponent -= 300;
    }
    while (exponent < -300) {
        x /= 1e300;
        exponent += 300;
    }
    return exponent < 0 ? x / maths_power_of_ten(-exponent)
                        : x * maths_power_of_ten(exponent);
}

bool number_parse(const char *text, int length, double *value)
{
    struct reader reader = { text, text + length };
    struct mantissa mantissa = { 0, 0, 0 };
    int exponent = 0;
    int whole = read_digits(&reader, &mantissa);
    int whole_dropped = mantissa.dropped;
    int decimals = next_is(&reader, '.') ? read_digits(&reader, &mantissa) : 0;

    if (whole + decimals == 0)
        return false;
    if (next_is(&reader, 'E') && !read_exponent(&reader, &exponent))
        return false;

    /* the dropped decimals change nothing; dropped whole digits do */
    int decimals_read = decimals - (mantissa.dropped - whole_dropped);
    *value = scale((double)mantissa.value,
                   exponent + whole_dropped - decimals_read);
    return reader.next == reader.end;
}

/* ---- to text ---- */

/* A number as d.ddd times ten to a power */
struct decimal {
    char digits[MAX_PARSED_DIGITS + 1];
    int count;                          /* no zeros at the end */
    int exponent;
};

static uint64_t whole_power_of_ten(int exponent)
{
    uint64_t power = 1;

    while (exponent-- > 0)
        power *= 10;
    return power;
}

/* x > 0 */
static int decimal_exponent(double x)
{
    int exponent = (int)maths_floor(maths_log(x) / 2.302585092994046);

    /* the logarithm may be just off beside a power of ten */
    if (scale(x, -exponent) >= 10)
        exponent++;
    else if (scale(x, -exponent) < 1)
        exponent--;
    return exponent;
}

static struct decimal to_decimal(double x, int digits)
{
    struct decimal decimal = { .exponent = decimal_exponent(x) };
    uint64_t rounded =
        (uint64_t)(scale(x, digits - 1 - decimal.exponent) + 0.5);

    if (rounded >= whole_power_of_ten(digits)) {        /* 9.99.. to 10 */
        rounded /= 10;
        decimal.exponent++;
    }
    for (int i = digits - 1; i >= 0; i--, rounded /= 10)
        decimal.digits[i] = '0' + rounded % 10;
    decimal.count = digits;
    while (decimal.count > 1 && decimal.digits[decimal.count - 1] == '0')
        decimal.count--;
    return decimal;
}

static char *write_exponent(char *text, int exponent)
{
    *text++ = 'E';
    if (exponent < 0) {
        *text++ = '-';
        exponent = -exponent;
    }
    if (exponent >= 100)
        *text++ = '0' + exponent / 100;
    if (exponent >= 10)
        *text++ = '0' + exponent / 10 % 10;
    *text++ = '0' + exponent % 10;
    return text;
}

/* The digits with the point after the first `whole` of them; `whole` is
 * negative or 0 when zeros come first */
static char *write_digits(char *text, const struct decimal *decimal, int whole)
{
    int last = decimal->count > whole ? decimal->count : whole;

    for (int i = whole < 1 ? whole - 1 : 0; i < last; i++) {
        if (i == whole)
            *text++ = '.';
        *text++ = i >= 0 && i < decimal->count ? decimal->digits[i] : '0';
    }
    return text;
}

void number_format(char *text, double x, int digits)
{
    if (x < 0) {
        *text++ = '-';
        x = -x;
    }
    if (x == 0) {
        text[0] = '0';
        text[1] = '\0';
        return;
    }
    if (x < LARGEST_PLAIN && maths_is_whole(x))
        digits = NUMBER_KEPT_DIGITS;

    struct decimal decimal = to_decimal(x, digits);
    if (decimal.exponent >= 15 || decimal.exponent < -MAX_LEADING_ZEROS - 1) {
        text = write_digits(text, &decimal, 1);
        text = write_exponent(text, decimal.exponent);
    } else
        text = write_digits(text, &decimal, decimal.exponent + 1);
    *text = '\0';
}

void number_group(char *text)
{
    int start = text[0] == '-', end = start, length;

    while (text[end] >= '0' && text[end] <= '9')
        end++;
    for (length = end; text[length]; length++)
        ;
    for (int comma = end - 3; comma > start; comma -= 3) {
        if (length + 1 >= NUMBER_TEXT_SIZE)
            return;
        for (int i = ++length; i > comma; i--)
            text[i] = text[i - 1];
        text[comma] = ',';
    }
}
