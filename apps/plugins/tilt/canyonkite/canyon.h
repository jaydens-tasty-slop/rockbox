/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Canyon Kite's rules: a canyon without an end, rings in it and a kite that
 * flies through. Plain C; tests/canyon_test.c flies it on a PC.
 *
 * Lengths are in 1/512 of a unit, as the 3D engine has them: x to the right,
 * y up and z ahead. A unit is about a metre. */
#ifndef CANYONKITE_CANYON_H
#define CANYONKITE_CANYON_H

#include <stdbool.h>

#define UNIT 512
#define STEPS_A_SECOND 50

/* The canyon is made of slices, and what they are like follows from their
 * number and the game's seed: nothing of it is stored */
#define SLICE (2 * UNIT)

/* The kite keeps between these heights; the walls are higher */
#define LOWEST      (UNIT / 2)
#define HIGHEST     (5 * UNIT)
#define WALL_HEIGHT (6 * UNIT)

#define RING_RADIUS (UNIT * 5 / 4)
#define FIRST_RING  14                  /* its slice */
#define RING_EVERY  11                  /* slices */

struct canyon { unsigned seed; };

/* The middle of the canyon and half its width on the ground, at a slice's
 * near edge; and between two slices, at any z */
int canyon_middle(const struct canyon *canyon, int slice);
int canyon_half_width(const struct canyon *canyon, int slice);
int canyon_middle_at(const struct canyon *canyon, int z);

struct ring { int x, y, z; };
struct ring canyon_ring(const struct canyon *canyon, int number);

/* Any number below `limit` that belongs to a place in the canyon */
int canyon_noise(const struct canyon *canyon, int slice, int which,
                 int limit);

enum flight_event { FLIES, THROUGH_RING, PAST_RING, HITS_CANYON };

struct flight {
    struct canyon canyon;
    int x, y, z;
    int speed_x, speed_y;               /* a step */
    int rings, next_ring;               /* flown through; the next one */
    int steps_left;                     /* on the clock */
    bool has_clock;
    int unhurt_for;                     /* steps before it can cost again */
};

void flight_begin(struct flight *flight, unsigned seed, bool has_clock);
/* One step of 1/50 s. The lean is in hundredths of a degree: right, and
 * towards the user, which is up. */
enum flight_event flight_step(struct flight *flight, int lean_x, int lean_y);
/* How far it goes ahead in a step */
int flight_speed(const struct flight *flight);

#endif
