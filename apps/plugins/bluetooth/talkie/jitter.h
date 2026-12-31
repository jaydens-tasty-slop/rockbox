/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The jitter buffer: sound packets come early, late and in bursts, and leave
 * at an even pace. It waits as little as the link allows: more after it ran
 * dry, less again when some were always to spare. Plain C. */
#ifndef TALKIE_JITTER_H
#define TALKIE_JITTER_H

#include "packet.h"

#define JITTER_SLOTS    16              /* a power of two */

enum jitter_result
{
    JITTER_NOTHING,                     /* nobody talks, or it is filling up */
    JITTER_PACKET,
    JITTER_MISSING,                     /* one was lost or is late: fill in */
    JITTER_END,                         /* that was all of this talk; once */
};

struct jitter
{
    uint8_t bytes[JITTER_SLOTS][SOUND_BYTES];
    bool full[JITTER_SLOTS];
    int count;
    bool playing;
    bool ended;                         /* no more will come in this talk */
    uint16_t next;                      /* the number to play */
    uint16_t newest;
    long first_came;                    /* ms; while it fills up */
    int target;                         /* packets to wait for */
    int dry;                            /* in a row */
    int spare, spare_packets;           /* the fewest left in that many */
    bool one_too_many;                  /* leave a quiet one out */
    /* since jitter_reset(), for reports and tests */
    int played, missing, skipped, too_late;
};

void jitter_reset(struct jitter *jitter);
void jitter_put(struct jitter *jitter, const uint8_t *bytes, int size,
                long now_ms);
void jitter_end(struct jitter *jitter);         /* the other one let go */
/* The next packet's worth, each time the speaker needs it. *bytes is valid
 * until the next call of any of these. */
enum jitter_result jitter_take(struct jitter *jitter, const uint8_t **bytes,
                               long now_ms);

#endif
