/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Finds the pitch of a sound. Plain C without Rockbox: it is tested on a PC
 * with made-up tones.
 *
 * It looks for the time after which the sound repeats itself, as YIN does
 * (de Cheveigne and Kawahara, 2002). That works for sounds whose lowest
 * partial is weak or missing, as a small microphone hears a bass. The search
 * is on a quarter of the samples; the result is then sharpened on all of
 * them, over as many periods as there are. */
#ifndef TUNER_PITCH_H
#define TUNER_PITCH_H

#include <stdbool.h>
#include <stdint.h>

#define PITCH_LOWEST_HZ     27          /* a piano's lowest A, and less than
                                         * a five-string bass's B */
#define PITCH_HISTORY       4096        /* samples it looks at */
#define PITCH_MAX_RATE      48000

struct pitch {
    int millihertz;             /* 0: no clear pitch */
    int level;                  /* loudness: the samples' root mean square */
};

void pitch_reset(unsigned rate);
/* The latest samples (one channel), at most PITCH_HISTORY at a time */
void pitch_feed(const int16_t *samples, int count);
/* The pitch of the last PITCH_HISTORY samples. Sounds quieter than
 * `quietest` are not looked at. */
struct pitch pitch_detect(int quietest);

#endif
