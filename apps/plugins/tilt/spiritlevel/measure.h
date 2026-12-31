/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What a spirit level shows, from where gravity points. Plain C;
 * tests/measure_test.c checks it on a PC. Angles are in hundredths of a
 * degree. */
#ifndef SPIRITLEVEL_MEASURE_H
#define SPIRITLEVEL_MEASURE_H

#include <stdbool.h>

/* How the player is used */
enum pose {
    LIES_FLAT,          /* on its back: level both ways */
    STANDS,             /* on its lower or upper edge */
    ON_ITS_SIDE,        /* on its left or right edge */
};

struct reading {
    enum pose pose;
    /* How far the lower side is down, along the screen: to the right and
     * towards its lower edge. Standing, only the one along the edge below
     * counts, and the other is 0. */
    int x, y;
    int total;          /* the steepest way */
};

/* What is wrong with the sensor when the player lies flat */
struct offset { int x, y; };

/* Gravity in thousandths, along the screen (right, down) and into it. `was`
 * is the pose so far, so that it doesn't flicker between two. */
struct reading measure(int right, int down, int into, struct offset offset,
                       enum pose was);

/* From two readings without an offset, at the same spot and turned by half a
 * turn: the slope of the table changes sides, the sensor's error doesn't */
struct offset offset_from(struct reading one, struct reading turned);

/* An angle in tenths of a percent, which are millimetres in a metre too */
int slope_of(int angle);

#endif
