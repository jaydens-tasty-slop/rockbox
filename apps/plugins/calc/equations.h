/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef CALC_EQUATIONS_H
#define CALC_EQUATIONS_H

#include <stdbool.h>

enum roots {
    ROOTS_NONE, ROOTS_ONE, ROOTS_TWO,
    ROOTS_COMPLEX,              /* first + second i and first - second i */
    ROOTS_ALL,                  /* 0 = 0: any x will do */
};

/* a x^2 + b x + c = 0. The smaller root is first. */
enum roots solve_quadratic(double a, double b, double c,
                           double *first, double *second);

/* row[0] x + row[1] y = row[2], twice. ROOTS_ONE: x and y are set. */
enum roots solve_pair(const double upper[3], const double lower[3],
                      double *x, double *y);

/* The x nearest to `start`, as a rule, where the function is 0. The function
 * returns false where it has no value. */
typedef bool (*real_function)(double x, double *y);
bool solve_function(real_function function, double start, double *x);

#endif
