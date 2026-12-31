/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A tempo from the times of taps. */
#ifndef BEAT_TAPPING_H
#define BEAT_TAPPING_H

#include <stdbool.h>

/* A tap at a time in ticks; returns the tempo of the taps so far, or 0 for
 * the first of them. A pause or a clearly different pace starts anew. */
int tapping_add(long now);
/* One tap came and no second in time */
bool tapping_given_up(long now);

#endif
