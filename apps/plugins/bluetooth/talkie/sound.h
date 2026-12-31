/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The microphone and the speaker, both at once, 44.1 kHz mono */
#ifndef TALKIE_SOUND_H
#define TALKIE_SOUND_H

#include "plugin.h"

/* Stops the music. Opening it again only empties it. */
void sound_open(void);
void sound_close(void);

/* What came from the microphone: all `count` samples, or false for not yet */
bool sound_read(int16_t *samples, int count);

/* To the speaker. What isn't queued in time is silence. */
void sound_play(const int16_t *samples, int count);
int sound_queued(void);                 /* samples still to be played */

/* Nobody read or played for a while: forget what is old */
void sound_flush(void);

#endif
