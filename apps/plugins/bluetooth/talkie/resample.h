/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Between the players' 44.1 kHz and a quarter of it, which is what is sent.
 * A whole ratio: one short filter, no drifting position. Plain C. */
#ifndef TALKIE_RESAMPLE_H
#define TALKIE_RESAMPLE_H

#include <stdint.h>

#define RESAMPLE_RATIO  4
#define RESAMPLE_TAPS   48              /* a multiple of the ratio */
#define RESAMPLE_MAX    32              /* samples at the low rate in a call */

struct downsampler
{
    int16_t past[RESAMPLE_TAPS - RESAMPLE_RATIO];
    int previous, level;                /* takes the microphone's offset off */
};
struct upsampler
{
    int16_t past[RESAMPLE_TAPS / RESAMPLE_RATIO - 1];
};

/* `count` is at the low rate; the other side has RESAMPLE_RATIO times it */
void downsample(struct downsampler *state, const int16_t *from, int16_t *to,
                int count);
void upsample(struct upsampler *state, const int16_t *from, int16_t *to,
              int count);

#endif
