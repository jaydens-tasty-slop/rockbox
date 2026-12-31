/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What goes on in the character: whether it is awake, what it attends to and
 * what it does next. It knows nothing of the screen or of sound; it is told
 * what happens and says which pose to take. */
#ifndef SAY_AGAIN_MIND_H
#define SAY_AGAIN_MIND_H

#include "acts.h"
#include "obbo.h"

/* What its ears and mouth are busy with */
enum attention {
    ATTENTION_FREE,
    ATTENTION_WAITING,          /* listens, and it is quiet */
    ATTENTION_HEARING,          /* someone speaks */
    ATTENTION_SPEAKING,
    ATTENTION_DANCING,
};

enum mood { MOOD_AWAKE, MOOD_BORED, MOOD_ASLEEP };

void mind_start(long now);
void mind_attend(enum attention attention, long now);
/* Touched, on its left or right half. What it does depends on how often. */
void mind_touch(enum obbo_part part, bool right_half, long now);
/* Look at something, -100..100 from the middle, for a moment */
void mind_look_at(int right, int up, long now);
/* While dancing: a beat of the music, now */
void mind_beat(long now);
/* Do this next, whatever is on */
void mind_do(enum act act, long now);

/* Many times a second: sets the pose to aim for. `loudness` of what it
 * says or hears, 0..100. Returns a noise to make, or NOISE_NONE. */
enum noise mind_tick(int loudness, long now);
enum mood mind_mood(long now);

#endif
