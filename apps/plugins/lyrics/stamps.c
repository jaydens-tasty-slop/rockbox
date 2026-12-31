/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "stamps.h"

#define MAX_MINUTE_DIGITS 3
#define LATEST (999 * 60000 + 59999)

static bool is_digit(char c)
{
    return c >= '0' && c <= '9';
}

int digits_read(const char *text, int count)
{
    int value = 0;

    for (int i = 0; i < count; i++) {
        if (!is_digit(text[i]))
            return -1;
        value = value * 10 + (text[i] - '0');
    }
    return value;
}

void digits_write(char *text, int value, int count)
{
    while (count-- > 0) {
        text[count] = '0' + value % 10;
        value /= 10;
    }
}

static int digit_run(const char *text, int length)
{
    int count = 0;

    while (count < length && is_digit(text[count]))
        count++;
    return count;
}

/* What follows the seconds: nothing, or a point (some write a colon) and
 * hundredths or milliseconds. Returns its length, or -1. */
static int read_fraction(const char *text, int length, struct stamp *stamp)
{
    int digits;

    stamp->decimals = 0;
    if (length < 1 || (text[0] != '.' && text[0] != ':'))
        return 0;
    digits = digit_run(text + 1, length - 1);
    if (digits != 2 && digits != 3)
        return -1;
    stamp->decimals = digits;
    stamp->time += digits_read(text + 1, digits) * (digits == 2 ? 10 : 1);
    return digits + 1;
}

bool stamp_read(const char *text, int length, char bracket,
                struct stamp *stamp)
{
    char closing = bracket == '[' ? ']' : '>';
    int minute_digits, position, fraction;

    if (length < 1 || text[0] != bracket)
        return false;
    minute_digits = digit_run(text + 1, length - 1);
    position = 1 + minute_digits;
    if (minute_digits < 1 || minute_digits > MAX_MINUTE_DIGITS ||
        length < position + 4 || text[position] != ':')
        return false;
    int seconds = digits_read(text + position + 1, 2);
    if (seconds < 0)
        return false;
    stamp->time = (digits_read(text + 1, minute_digits) * 60 + seconds) * 1000;
    position += 3;

    fraction = read_fraction(text + position, length - position, stamp);
    if (fraction < 0)
        return false;
    position += fraction;
    if (position >= length || text[position] != closing)
        return false;
    stamp->length = position + 1;
    return true;
}

bool stamp_read_any(const char *text, int length, struct stamp *stamp)
{
    return stamp_read(text, length, '<', stamp) ||
           stamp_read(text, length, '[', stamp);
}

int stamp_write(char text[STAMP_TEXT], char bracket,
                const struct stamp *stamp)
{
    int time = stamp->time < 0 ? 0 : stamp->time > LATEST ? LATEST
                                                           : stamp->time;
    int minutes = time / 60000, length = 0;
    int minute_digits = minutes > 99 ? 3 : 2;
    int decimals = stamp->decimals == 3 ? 3 : 2;

    text[length++] = bracket;
    digits_write(text + length, minutes, minute_digits);
    length += minute_digits;
    text[length++] = ':';
    digits_write(text + length, time / 1000 % 60, 2);
    length += 2;
    text[length++] = '.';
    digits_write(text + length, time % 1000 / (decimals == 3 ? 1 : 10),
                 decimals);
    length += decimals;
    text[length++] = bracket == '[' ? ']' : '>';
    text[length] = '\0';
    return length;
}
