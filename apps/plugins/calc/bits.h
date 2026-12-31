/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A programmer's calculator: whole numbers of 8 to 64 bits. It works at once,
 * from left to right, like a pocket calculator. */
#ifndef CALC_BITS_H
#define CALC_BITS_H

#include <stdbool.h>
#include <stdint.h>

/* 64 binary digits, spaces between fours, a sign and the end */
#define BITS_TEXT_SIZE 84

enum bits_operation {
    BITS_NONE,
    BITS_ADD, BITS_SUBTRACT, BITS_MULTIPLY, BITS_DIVIDE,
    BITS_AND, BITS_OR, BITS_XOR, BITS_SHIFT_LEFT, BITS_SHIFT_RIGHT,
    BITS_OPERATIONS
};

struct bits {
    uint64_t value;             /* on show; no bits above the width */
    uint64_t left;              /* waits for the operation */
    uint8_t operation;
    uint8_t width;              /* 8, 16, 32 or 64 */
    uint8_t base;               /* being typed in: 2, 8, 10 or 16 */
    bool is_signed;
    bool typing;                /* the next digit goes on with the value */
};

/* The state after damage or at first */
void bits_reset(struct bits *bits);
bool bits_is_valid(const struct bits *bits);

/* false: it does not fit, or is no digit of the base */
bool bits_type(struct bits *bits, int digit);
void bits_backspace(struct bits *bits);
void bits_clear(struct bits *bits);
/* These return false for a division by zero, and change nothing then */
bool bits_operate(struct bits *bits, enum bits_operation operation);
bool bits_equals(struct bits *bits);
void bits_invert(struct bits *bits);
void bits_negate(struct bits *bits);
void bits_flip(struct bits *bits, int bit);
/* Signed numbers keep their value where it fits */
void bits_set_width(struct bits *bits, int width);

/* In groups: 1111 0000, DEAD BEEF, -1,234. The base may be another than the
 * one being typed in. */
void bits_format(const struct bits *bits, uint64_t value, int base,
                 char text[BITS_TEXT_SIZE]);

#endif
