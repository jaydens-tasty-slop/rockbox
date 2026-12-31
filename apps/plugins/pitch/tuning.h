/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Speed and pitch, and how each depends on the other. No sound and no
 * drawing.
 *
 * Playing a song faster raises its pitch by the same factor, as on a
 * turntable. Time stretch makes up the difference between the two where they
 * are set apart. */
#ifndef PITCH_TUNING_H
#define PITCH_TUNING_H

#include <stdbool.h>

/* Speed, pitch and stretch are in hundredths of a percent */
#define PERCENT 100
#define NORMAL  (100 * PERCENT)

/* What the player can do */
#define LOWEST_PITCH    (50 * PERCENT)
#define HIGHEST_PITCH   (200 * PERCENT)
#define LEAST_STRETCH   (35 * PERCENT)
#define MOST_STRETCH    (250 * PERCENT)

#define SEMITONE        100             /* cents */
#define OCTAVE          (12 * SEMITONE)

struct tuning {
    int speed, pitch;
    bool apart;                         /* false: the pitch is the speed */
    bool at_limit;                      /* the last change was cut short */
};

void tuning_set_speed(struct tuning *tuning, int speed);
void tuning_set_pitch(struct tuning *tuning, int pitch);
/* Together, the speed becomes the pitch's */
void tuning_set_apart(struct tuning *tuning, bool apart);
void tuning_reset(struct tuning *tuning);

bool tuning_is_normal(const struct tuning *tuning);
/* How much faster than its pitch the song plays */
int tuning_stretch(const struct tuning *tuning);
int speed_from_stretch(int pitch, int stretch);

int cents_from_pitch(int pitch);
int pitch_from_cents(int cents);        /* -OCTAVE..OCTAVE */

/* `value` moved by a step to a whole number of steps */
int whole_step(int value, int step, int direction);

#endif
