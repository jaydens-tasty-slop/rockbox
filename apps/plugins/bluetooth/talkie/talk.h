/* SPDX-License-Identifier: GPL-2.0-or-later */
/* When this player's microphone is sent. Plain C; its clock is the packets. */
#ifndef TALKIE_TALK_H
#define TALKIE_TALK_H

#include "voice.h"

enum talk_mode
{
    TALK_PUSH,                  /* while the key is held, or from one short
                                 * press to the next */
    TALK_OPEN,                  /* while somebody speaks, one side at a time:
                                 * the speaker's sound reaches the microphone */
    TALK_HEADPHONES,            /* while somebody speaks, both at once */
    TALK_MODES
};

struct talk
{
    enum talk_mode mode;
    bool muted;                 /* with an open microphone */

    bool sending;
    bool stays_on;              /* since a short press */
    bool key_was_held;
    int held;                   /* packets; -1: until let go it doesn't count */
    int since_other;            /* packets since the other one was heard */
    struct voice voice;
};

struct talk_input
{
    int decibels;               /* of the microphone */
    bool key;                   /* held now */
    bool other_heard;           /* the other one's voice is being played */
    bool gives_way;             /* true on one of the two players only */
};

void talk_set_mode(struct talk *talk, enum talk_mode mode);
/* Once for each packet; returns whether to send it */
bool talk_update(struct talk *talk, struct talk_input input);
/* Not sending, the key let go: the microphone stood still for a while */
void talk_stop(struct talk *talk);

#endif
