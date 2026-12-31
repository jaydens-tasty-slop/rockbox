/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Both directions of the talk: from the microphone to the other player, and
 * from there to the speaker. No drawing. */
#ifndef TALKIE_CONVERSATION_H
#define TALKIE_CONVERSATION_H

#include "talk.h"

/* For the screen */
struct conversation
{
    enum talk_mode mode;
    bool muted;
    bool sending;
    bool stays_on;              /* without the key: see talk.h */
    bool hearing;               /* the other one talks */
    int my_level, other_level;  /* 0..100 */
    bool link_away;             /* it may come back; a held key goes on then */
    bool not_getting_through;   /* what we say */
    bool breaking_up;           /* what they say */
};

void conversation_begin(void);
void conversation_end(void);
void conversation_message(const uint8_t *data, int size);
/* About 50 times a second. `key`: the talk key is held. */
void conversation_tick(bool key);
const struct conversation *conversation_state(void);

/* Packets since conversation_begin(), for the log of a TALKIE_TEST build */
struct conversation_counts
{
    int numbered, left_out, waiting;    /* ours */
    int played, missing, skipped, too_late, target;     /* jitter.h */
};
void conversation_counts(struct conversation_counts *counts);

void conversation_set_mode(enum talk_mode mode);
void conversation_toggle_mute(void);

#endif
