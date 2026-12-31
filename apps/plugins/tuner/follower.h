/* SPDX-License-Identifier: GPL-2.0-or-later */
/* From readings that jump about to something that can be looked at: which
 * note is meant, how far off it is, and whether it is in tune. Plain C. */
#ifndef TUNER_FOLLOWER_H
#define TUNER_FOLLOWER_H

#include <stdbool.h>

struct reading {
    int note;                   /* NO_NOTE: nothing has been heard yet */
    int off;                    /* from the note, tenths of a cent; above 0
                                 * is too high */
    int millihertz;
    bool sounding;              /* false: it is the last one heard */
    bool in_tune;               /* it has been right for a moment */
};
extern struct reading reading;

void follower_reset(void);
/* A pitch was heard. `wanted` is the note it is to be, or NO_NOTE for
 * whichever is nearest. */
void follower_hear(int pitch, int millihertz, int wanted);
/* Nothing was heard this time */
void follower_miss(void);

#endif
