/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Numbers from text and to text. */
#ifndef CALC_NUMBER_H
#define CALC_NUMBER_H

#include <stdbool.h>

/* Long enough for any number written here, grouped or not */
#define NUMBER_TEXT_SIZE 32

#define NUMBER_SHOWN_DIGITS 12  /* two or three fewer than are right */
#define NUMBER_KEPT_DIGITS  15  /* to go on with a result as if typed */

/* Read `length` characters: digits, a point, E and an exponent. false: not a
 * number, such as "." or "1.2.3" or "5E" */
bool number_parse(const char *text, int length, double *value);

/* Write x with at most `digits` significant digits: "1234.5", "-0.02", and
 * as "1.5E20" when it is 1e15 or more or tiny. Whole numbers below 1e15 keep
 * all their digits. `text` holds NUMBER_TEXT_SIZE. */
void number_format(char *text, double x, int digits);

/* Put a comma between the thousands of a number's whole part, in place.
 * `text` holds NUMBER_TEXT_SIZE. */
void number_group(char *text);

#endif
