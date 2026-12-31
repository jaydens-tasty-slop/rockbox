/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The microphone. It runs all the time into a few buffers; listener_hear()
 * takes what has come and says what pitch it has. */
#ifndef TUNER_LISTENER_H
#define TUNER_LISTENER_H

#include "plugin.h"
#include "pitch.h"

/* Stops the music */
void listener_init(void);
void listener_start(void);
void listener_stop(void);
/* `gain` in the player's own steps */
void listener_set_gain(int gain);
/* false: nothing new yet. `quietest`: as for pitch_detect() */
bool listener_hear(int quietest, struct pitch *pitch);

#endif
