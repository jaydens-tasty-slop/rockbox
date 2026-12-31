/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Angles from lengths, and small sums the tilt apps share. Plain C. */
#ifndef TILT_ANGLE_H
#define TILT_ANGLE_H

#include "lib/ui/ui_numbers.h"

/* Angles are in hundredths of a degree */
#define DEGREES(n) ((n) * 100)

#define COUNT(array) (int)(sizeof(array) / sizeof((array)[0]))

struct polar { int angle, length; };

/* The direction and length of x, y: 0 along x, 9000 along y, -18000..18000.
 * Right to 0.02 degrees for lengths from 50 up to 100000. */
struct polar to_polar(int x, int y);

/* An angle brought back to -18000..18000 */
int wrap_angle(int angle);

/* 1000 times the sine, and the cosine */
int sine(int angle);
int cosine(int angle);

static inline int smaller(int a, int b) { return a < b ? a : b; }
static inline int larger(int a, int b)  { return a > b ? a : b; }

/* From `value` towards `target`, by at most `step` */
static inline int approach(int value, int target, int step)
{
    return value + ui_clamp(target - value, -step, step);
}

/* The next number of a sequence that `state` holds, 0 <= n < limit */
int random_below(unsigned *state, int limit);

#endif
