/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The conversation: it listens, or it speaks, never both at once, so that it
 * can't hear itself. */
#ifndef SAY_AGAIN_TALK_H
#define SAY_AGAIN_TALK_H

#include "ear.h"
#include "keep.h"
#include "noises.h"

enum talk_state {
    TALK_OFF,                   /* quiet: the microphone is not in use */
    TALK_WAITING, TALK_HEARING, TALK_SPEAKING,
    TALK_NOISE,                 /* a noise of its own; then it listens again */
    TALK_KEEPING,               /* writing a file */
};

/* Takes the music's memory, and so stops the music. false: there is not
 * enough. */
bool talk_start(void);
/* Back to quiet, and the music goes on where it was, if `with_music` */
void talk_stop(bool with_music);
/* For a menu, or anything else that takes a while */
void talk_pause(void);
void talk_resume(void);

/* Many times a second */
void talk_tick(long now);
enum talk_state talk_state(void);
/* How loud the one is that is heard now, 0..100 */
int talk_heard_loudness(void);

/* A noise is left out while someone speaks or music plays */
void talk_make_noise(enum noise noise);

bool talk_has_phrase(void);
/* Say the last phrase once more, in this voice */
void talk_repeat(enum voice voice);
/* The voice it speaks in now, or spoke in last */
enum voice talk_voice(void);
/* Write what it said last to a file; keep_name() is its name */
void talk_keep(void);
/* KEEP_DONE or KEEP_FAILED once after each talk_keep(), else KEEP_GOES_ON */
enum keeping talk_keep_result(void);

#endif
