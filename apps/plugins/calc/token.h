/* SPDX-License-Identifier: GPL-2.0-or-later */
/* An expression is a string with one character for each thing a key types:
 * a digit, an operator, or a whole function with its bracket. So the cursor
 * and backspace never land inside "sin(", and the string can be kept on the
 * card as it is. Digits and the usual operators stand for themselves. */
#ifndef CALC_TOKEN_H
#define CALC_TOKEN_H

#include <stdbool.h>

enum token {
    TOKEN_END = 0,

    /* functions: each opens a bracket */
    TOKEN_SIN = 1, TOKEN_COS, TOKEN_TAN, TOKEN_ASIN, TOKEN_ACOS, TOKEN_ATAN,
    TOKEN_LN, TOKEN_LOG, TOKEN_SQUARE_ROOT, TOKEN_CUBE_ROOT, TOKEN_ABS,

    /* between two numbers, beside + - * / ^ */
    TOKEN_ROOT,                 /* 3 root 8 is 2 */
    TOKEN_MODULO, TOKEN_COMBINATIONS, TOKEN_PERMUTATIONS,

    /* after a number, beside ! and % */
    TOKEN_SQUARED, TOKEN_CUBED, TOKEN_RECIPROCAL,

    TOKEN_PI, TOKEN_EULER, TOKEN_ANSWER,
    TOKEN_STORE,                /* at the end: into the variable after it */

    TOKEN_EXPONENT = 'E',       /* within a number: 1.5E-7 */
};

enum token_kind {
    KIND_END,
    KIND_NUMBER,                /* a digit, a point or E */
    KIND_CONSTANT,              /* stands for a value: pi, Ans, a variable */
    KIND_OPEN,                  /* ( or a function */
    KIND_CLOSE,
    KIND_BINARY,                /* minus too: it depends on what is before */
    KIND_POSTFIX,
    KIND_STORE,
    KIND_UNKNOWN,               /* not from a key: a damaged file */
};

/* Variables are typed as x, A, B, C and D */
enum { VARIABLE_X, VARIABLE_COUNT = 5 };

enum token_kind token_kind(char token);
/* The number of the variable, or -1 */
int token_variable(char token);

/* After this token a number, bracket or function comes next, not an operator */
bool token_wants_value(char token);
/* How many tokens the number that starts here has; 0: none does */
int token_number_length(const char *tokens);

#endif
