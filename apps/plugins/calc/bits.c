/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "bits.h"

static uint64_t mask(const struct bits *bits)
{
    return bits->width == 64 ? ~0ull : (1ull << bits->width) - 1;
}

static bool is_negative(const struct bits *bits, uint64_t value)
{
    return bits->is_signed && ((value >> (bits->width - 1)) & 1);
}

/* With the sign bit copied to the bits above the width */
static uint64_t extend(const struct bits *bits, uint64_t value)
{
    return is_negative(bits, value) ? value | ~mask(bits) : value;
}

static uint64_t magnitude(const struct bits *bits, uint64_t value)
{
    return is_negative(bits, value) ? (0 - value) & mask(bits) : value;
}

void bits_reset(struct bits *bits)
{
    *bits = (struct bits){ .width = 32, .base = 10, .is_signed = true };
}

bool bits_is_valid(const struct bits *bits)
{
    bool width = bits->width == 8 || bits->width == 16 || bits->width == 32 ||
                 bits->width == 64;
    bool base = bits->base == 2 || bits->base == 8 || bits->base == 10 ||
                bits->base == 16;

    return width && base && bits->operation < BITS_OPERATIONS &&
           (bits->value & ~mask(bits)) == 0 && (bits->left & ~mask(bits)) == 0;
}

/* ---- typing ---- */

bool bits_type(struct bits *bits, int digit)
{
    uint64_t before = bits->typing ? bits->value : 0;
    /* decimal digits of a signed number stop at its largest */
    uint64_t largest = bits->is_signed && bits->base == 10 ? mask(bits) >> 1
                                                           : mask(bits);

    if (digit >= bits->base || before > (largest - digit) / bits->base)
        return false;
    bits->value = before * bits->base + digit;
    bits->typing = true;
    return true;
}

void bits_backspace(struct bits *bits)
{
    if (bits->base == 10 && is_negative(bits, bits->value))
        bits->value = (0 - magnitude(bits, bits->value) / 10) & mask(bits);
    else
        bits->value /= bits->base;
    bits->typing = true;
}

void bits_clear(struct bits *bits)
{
    bits->value = bits->left = 0;
    bits->operation = BITS_NONE;
    bits->typing = false;
}

/* ---- working out ---- */

static uint64_t divide(const struct bits *bits)
{
    uint64_t a = magnitude(bits, bits->left), b = magnitude(bits, bits->value);
    bool left_negative = is_negative(bits, bits->left);
    bool right_negative = is_negative(bits, bits->value);

    return left_negative != right_negative ? 0 - a / b : a / b;
}

static uint64_t shift(const struct bits *bits, bool to_the_left)
{
    uint64_t count = bits->value;

    if (to_the_left)
        return count < bits->width ? bits->left << count : 0;
    if (count >= bits->width)
        count = bits->width - 1;        /* all sign bits, or nearly none */
    uint64_t shifted = (uint64_t)((int64_t)extend(bits, bits->left) >> count);
    if (bits->is_signed)
        return shifted;
    return bits->value < bits->width ? bits->left >> count : 0;
}

static uint64_t calculate(const struct bits *bits)
{
    uint64_t a = bits->left, b = bits->value;

    switch (bits->operation) {
    case BITS_ADD:          return a + b;
    case BITS_SUBTRACT:     return a - b;
    case BITS_MULTIPLY:     return a * b;
    case BITS_DIVIDE:       return divide(bits);
    case BITS_AND:          return a & b;
    case BITS_OR:           return a | b;
    case BITS_XOR:          return a ^ b;
    case BITS_SHIFT_LEFT:   return shift(bits, true);
    case BITS_SHIFT_RIGHT:  return shift(bits, false);
    default:                return b;
    }
}

bool bits_equals(struct bits *bits)
{
    if (bits->operation == BITS_DIVIDE && bits->value == 0)
        return false;
    bits->value = calculate(bits) & mask(bits);
    bits->operation = BITS_NONE;
    bits->typing = false;
    return true;
}

bool bits_operate(struct bits *bits, enum bits_operation operation)
{
    /* two operators in a row: the second counts */
    bool nothing_typed = bits->operation != BITS_NONE && !bits->typing;

    if (!nothing_typed && !bits_equals(bits))
        return false;
    bits->left = bits->value;
    bits->operation = operation;
    bits->typing = false;
    return true;
}

/* A changed value counts as typed, but new digits start anew */
static void set_value(struct bits *bits, uint64_t value)
{
    bits->value = value & mask(bits);
    bits->typing = true;
}

void bits_invert(struct bits *bits)
{
    set_value(bits, ~bits->value);
}

void bits_negate(struct bits *bits)
{
    set_value(bits, 0 - bits->value);
}

void bits_flip(struct bits *bits, int bit)
{
    set_value(bits, bits->value ^ (1ull << bit));
}

void bits_set_width(struct bits *bits, int width)
{
    uint64_t value = extend(bits, bits->value), left = extend(bits, bits->left);

    bits->width = width;
    bits->value = value & mask(bits);
    bits->left = left & mask(bits);
}

/* ---- text ---- */

void bits_format(const struct bits *bits, uint64_t value, int base,
                 char text[BITS_TEXT_SIZE])
{
    char backwards[BITS_TEXT_SIZE];
    bool negative = base == 10 && is_negative(bits, value);
    int group = base == 10 || base == 8 ? 3 : 4;
    int count = 0, digits = 0;

    if (negative)
        value = magnitude(bits, value);
    do {
        if (digits > 0 && digits % group == 0)
            backwards[count++] = base == 10 ? ',' : ' ';
        backwards[count++] = "0123456789ABCDEF"[value % base];
        value /= base;
        digits++;
    } while (value > 0);
    if (negative)
        backwards[count++] = '-';

    while (count > 0)
        *text++ = backwards[--count];
    *text = '\0';
}
