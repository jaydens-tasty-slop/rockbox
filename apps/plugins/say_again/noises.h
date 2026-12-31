/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The character's own noises. They are sung by a small voice made of a buzz
 * and a hiss that go through two resonances, as a mouth does it. */
#ifndef SAY_AGAIN_NOISES_H
#define SAY_AGAIN_NOISES_H

#include "plugin.h"

enum noise {
    NOISE_NONE, NOISE_HELLO, NOISE_GIGGLE, NOISE_LAUGH, NOISE_HICCUP,
    NOISE_COO, NOISE_SNEEZE, NOISE_YAWN, NOISE_WAKE, NOISE_HOP, NOISE_KICK,
    NOISE_STOMP, NOISE_SNORE,
    NOISES
};

/* `rate`: frames a second */
void noise_start(enum noise noise, int rate);
/* Make the next samples; returns how many: fewer than asked at the end */
int noise_read(int16_t *samples, int count);

#endif
