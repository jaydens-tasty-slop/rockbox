/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Plays a sequence of beats as one unbroken stream of sound. Each click is
 * put at its exact frame while the stream is filled, by the sound output's
 * own interrupt, so nothing the screen does can move it. The screen follows
 * the sound: engine_heard() says which beat is in the ear now. */
#ifndef BEAT_ENGINE_H
#define BEAT_ENGINE_H

#include "plugin.h"
#include "click.h"
#include "sequence.h"

/* What is played next. Between engine_lock() and engine_unlock() anything in
 * it may be changed; it counts from the next beat on. */
extern struct sequence engine_sequence;
void engine_lock(void);
void engine_unlock(void);

void engine_play(void);
void engine_stop(void);
bool engine_running(void);
/* Several times a second while it runs. false: the last beat is over, and
 * the engine has stopped. */
bool engine_poll(void);

/* At once, also within the beat that is sounding */
void engine_set_tempo(int tempo);
/* Beat now, and keep time from here. The first of a run of taps starts a bar
 * and waits for the second before it goes on. */
void engine_tap(bool first);

/* `percent`: how loud the clicks are; the player's volume comes on top */
void engine_set_sound(enum click_sound sound, int percent);
/* A single click, to hear the sound; while it runs there are clicks enough */
void engine_try_sound(void);

#define PHASE_ONE 1024
struct heard {
    struct beat beat;           /* the beat that was heard last */
    int phase;                  /* from it to the next: 0..PHASE_ONE */
    int milliseconds;           /* the beat's length */
};
/* false: stopped, or nothing has been heard yet */
bool engine_heard(struct heard *heard);

#endif
