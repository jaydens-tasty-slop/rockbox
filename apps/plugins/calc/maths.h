/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The maths functions a calculator needs, in doubles. Plugins have no libm
 * and the players no double-precision hardware, so these are written to be
 * small and right to about 15 digits; 12 are shown.
 *
 * Nothing here knows about Rockbox: tests/ builds it on a PC. */
#ifndef CALC_MATHS_H
#define CALC_MATHS_H

#include <stdbool.h>

#define MATHS_PI    3.14159265358979323846
#define MATHS_E     2.71828182845904523536

/* Whole numbers up to this are exact */
#define MATHS_MAX_WHOLE 9007199254740992.0
/* Beyond this many radians or degrees an angle has no digits left */
#define MATHS_MAX_ANGLE 1e9

bool maths_is_finite(double x);
double maths_abs(double x);
double maths_floor(double x);
double maths_round(double x);           /* halves away from zero */
bool maths_is_whole(double x);
/* x, or the whole or half number it misses only by rounding errors. Never 0
 * for an x that isn't. */
double maths_snap(double x);

double maths_power_of_ten(int exponent);        /* -330..330 */
double maths_square_root(double x);             /* x >= 0 */
double maths_exp(double x);
double maths_log(double x);                     /* x > 0 */
double maths_log10(double x);
/* x >= 0, or a whole exponent. 0 to the 0 is 1. */
double maths_power(double x, double exponent);
/* x >= 0 or an odd whole degree; degree not 0 */
double maths_root(double degree, double x);

/* Angles in radians, or degrees */
double maths_sin(double angle, bool degrees);
double maths_cos(double angle, bool degrees);
double maths_asin(double x, bool degrees);      /* -1..1 */
double maths_acos(double x, bool degrees);
double maths_atan(double x, bool degrees);

double maths_factorial(double n);               /* whole, 0..170 */
double maths_combinations(double n, double k);  /* whole, 0 <= k <= n */
double maths_permutations(double n, double k);

#endif
