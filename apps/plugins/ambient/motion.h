/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Smooth and random numbers, for things that move by themselves. Whole
 * numbers only: these players have no floating point. */
#ifndef AMBIENT_MOTION_H
#define AMBIENT_MOTION_H

#include "plugin.h"

#define FULL_TURN 1024
#define SINE_ONE  1024

void motion_init(void);

/* The sine of an angle in 1/1024 turns, -SINE_ONE..SINE_ONE */
int sine(int angle);
static inline int cosine(int angle) { return sine(angle + FULL_TURN / 4); }

/* Smooth hills and valleys, 0..255: neighbouring places have neighbouring
 * heights, and places more than NOISE_CELL apart have nothing in common.
 * Move through it to make something flow. */
#define NOISE_CELL 256
int noise(int x, int y);

int random_below(int limit);
int random_between(int low, int high);  /* both included */
/* true about once in `ticks`, when asked every `elapsed` ticks */
bool happens_every(int ticks, int elapsed);

#endif
