/* SPDX-License-Identifier: GPL-2.0-or-later */
/* How loud things are.
 *
 * A level is in tenths of a decibel below full scale: 0 is the loudest sine
 * the format can hold, -200 a tenth of its height. A position is where a
 * level is shown, 0..FULL_POSITION from the bottom of a scale to its top,
 * and depends on the user's choice of scale. */
#ifndef VISUALIZER_LEVEL_H
#define VISUALIZER_LEVEL_H

#include "plugin.h"

#define SILENCE         (-1200)
#define FULL_POSITION   1000

/* log2 of a number, in 1/256 */
int log2_of(uint64_t number);
/* The level of a power (a square, or a mean of squares), when full scale is
 * 2^full_scale_bits */
int level_of_power(uint64_t power, int full_scale_bits);

int level_position(int level);
/* The same, whatever scale the user chose */
int level_decibel_position(int level);

/* The lines of the scale, from the top: false when there is no more. Labels
 * are "-20" for decibels and "50" for percent. */
struct scale_mark { int position; char label[8]; };
bool scale_mark(int index, int spacing, struct scale_mark *mark);

/* A level that rises at once and falls at the user's speed, and the highest
 * it has lately been */
struct falling_level {
    int16_t level;
    int16_t peak;
    int16_t peak_held;          /* ticks */
};
void falling_level_reset(struct falling_level *falling);
void falling_level_update(struct falling_level *falling, int level,
                          int elapsed);

#endif
