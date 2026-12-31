/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "talk.h"

#define SHORT_PRESS     10      /* packets, 0.3 s: at most this long */
#define ECHO_PACKETS    12      /* 0.4 s: the room, and what is still queued */

void talk_stop(struct talk *talk)
{
    talk->sending = talk->key_was_held = false;
    talk->stays_on = false;
    talk->held = 0;
    talk->since_other = ECHO_PACKETS;
    talk->voice.loud_packets = talk->voice.hold = 0;
}

void talk_set_mode(struct talk *talk, enum talk_mode mode)
{
    talk_stop(talk);
    talk->mode = mode;
    talk->muted = false;
}

static bool pushed(struct talk *talk, bool key)
{
    bool pressed = key && !talk->key_was_held;

    talk->key_was_held = key;
    if (talk->stays_on)
    {
        talk->stays_on = !pressed;
        talk->held = -1;        /* the press that ends it begins no new talk */
        return talk->stays_on;
    }
    if (!key)
    {
        talk->stays_on = talk->held > 0 && talk->held <= SHORT_PRESS;
        talk->held = 0;
        return talk->stays_on;
    }
    if (talk->held < 0)
        return false;
    talk->held++;
    return true;
}

/* Through the speaker the other one's voice would come back as ours, so who
 * began has the word; if both began at once, one of them gives way. */
static bool one_at_a_time(const struct talk *talk, bool speaking,
                          bool gives_way)
{
    bool other_talks = talk->since_other < ECHO_PACKETS;

    if (other_talks && (!talk->sending || gives_way))
        return false;
    return speaking;
}

bool talk_update(struct talk *talk, struct talk_input input)
{
    if (input.other_heard)
        talk->since_other = 0;
    else if (talk->since_other < ECHO_PACKETS)
        talk->since_other++;
    bool learn = talk->mode == TALK_HEADPHONES
              || talk->since_other >= ECHO_PACKETS;
    bool speaking = voice_update(&talk->voice, input.decibels, learn);

    if (talk->mode == TALK_PUSH)
        talk->sending = pushed(talk, input.key);
    else if (talk->muted)
        talk->sending = false;
    else if (talk->mode == TALK_OPEN)
        talk->sending = one_at_a_time(talk, speaking, input.gives_way);
    else
        talk->sending = speaking;
    return talk->sending;
}
