/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What an expression comes to.
 *
 * From loosest to tightest: + and -; * / and mod; a multiplication that is
 * not written (2pi, 3(4)); nCr and nPr; the minus of a negative number; ^
 * and roots, from the right; ! % and squares. So -2^2 is -4, and 1/2pi is
 * 1/(2pi). A percentage after + or - is of what it is added to: 200+10% is
 * 220. Brackets still open at the end are closed. */
#ifndef CALC_EVALUATE_H
#define CALC_EVALUATE_H

#include "token.h"

enum calc_error {
    CALC_OK,
    CALC_EMPTY,
    CALC_INCOMPLETE,            /* fine so far: it stops after an operator */
    CALC_MISSING_BRACKET,       /* a ) with no ( */
    CALC_MISPLACED,             /* something that can't be where it is */
    CALC_BAD_NUMBER,
    CALC_TOO_DEEP,
    CALC_DIVIDE_BY_ZERO,
    CALC_TOO_LARGE,
    CALC_NOT_REAL,              /* the root of -1 */
    CALC_UNDEFINED,             /* the tangent of 90 degrees */
    CALC_WHOLE_ONLY,            /* the factorial of 1.5 */
};

struct calc_values {
    double variables[VARIABLE_COUNT];
    double answer;
    bool degrees;
};

struct calc_result {
    enum calc_error error;
    double value;               /* finite; 0 with an error */
    int position;               /* of the token at fault */
    int store_to;               /* the variable the expression ends by
                                 * storing in, or -1. The caller stores. */
    int open_brackets;          /* closed at the end */
};

struct calc_result evaluate(const char *tokens,
                            const struct calc_values *values);

#endif
