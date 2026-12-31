/* SPDX-License-Identifier: GPL-2.0-or-later */
/* How loud it is, and whether that is somebody speaking. Plain C. */
#ifndef TALKIE_VOICE_H
#define TALKIE_VOICE_H

#include <stdbool.h>
#include <stdint.h>

/* The mean power in dB over the smallest there is: a full sine has 87 */
int loudness(const int16_t *samples, int count);
/* The same as 0..100, for a display */
int loudness_percent(int decibels);

/* Speech is what stands out from the quietest of the last seconds */
struct voice
{
    int noise;                  /* dB in sixteenths; 0: nothing heard yet */
    int loud_packets;           /* in a row */
    int hold;                   /* packets it stays on in a pause */
};

/* Once for each packet; returns whether somebody speaks. With `learn` off the
 * noise is not measured (what comes from the speaker isn't noise). */
bool voice_update(struct voice *voice, int decibels, bool learn);

#endif
