/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Plays what a function makes, and knows how loud it is at the moment it is
 * heard, for the mouth. */
#ifndef SAY_AGAIN_SPEAKER_H
#define SAY_AGAIN_SPEAKER_H

#include "plugin.h"

/* Makes the next samples and returns how many: fewer than asked at the end.
 * It is called from the sound output's interrupt. */
typedef int (*speaker_source)(int16_t *samples, int count);

/* Frames a second that the source has to make */
int speaker_rate(void);
void speaker_play(speaker_source source);
/* Fades out and waits for that, some hundredths of a second */
void speaker_stop(void);
bool speaker_is_on(void);
/* When the first sample of it was asked for: a tick */
long speaker_started(void);
/* 0..100 */
int speaker_loudness(void);

#endif
