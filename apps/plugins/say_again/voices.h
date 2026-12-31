/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The voices it repeats a phrase in: higher or lower, faster or slower,
 * backwards, or by several of it. */
#ifndef SAY_AGAIN_VOICES_H
#define SAY_AGAIN_VOICES_H

#include "plugin.h"

enum voice {
    VOICE_SQUEAKY, VOICE_GIANT, VOICE_ROBOT, VOICE_WOBBLY, VOICE_REVERSE,
    VOICE_CAVE, VOICE_TRIO,
    VOICE_MIXED,                /* another one each time */
    VOICES
};

/* What was said, as it was recorded */
struct recording {
    const int16_t *samples;
    int count, rate;
    int peak;
    int gain;                   /* to make it as loud as it can be, 1/256 */
};

#define MAX_SPEAKERS 3

/* A piece of the recording that is being played */
struct grain { int32_t position, step; };       /* 1/4096 samples */

/* One of those who speak it. Two grains always overlap: as one fades out the
 * next fades in, further on in the recording or not so far, and that is how
 * the speed is changed apart from the pitch. */
struct speaking {
    struct grain fading_out, fading_in;
    int age;                    /* of the new one, frames */
    int32_t time;               /* where in the recording it should be */
};

struct speech {
    struct recording recording;
    const struct voice_design *voice;
    int rate;                   /* frames a second to make */
    int half_grain;             /* how long two grains overlap, frames */
    int frames_made;
    struct speaking speakers[MAX_SPEAKERS];
};

void speech_start(struct speech *speech, const struct recording *recording,
                  enum voice voice, int rate);
/* Make the next samples; returns how many: fewer than asked at the end */
int speech_read(struct speech *speech, int16_t *samples, int count);
/* The voice to use for a phrase: itself, or what VOICE_MIXED comes to now */
enum voice voice_for_phrase(enum voice voice);

#endif
