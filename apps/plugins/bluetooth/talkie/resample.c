/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "resample.h"

/* A low pass at 4.9 kHz, 32768 in all: -0.7 dB at 4 kHz, -50 dB from 6.5 kHz.
 * Its second half is its first in reverse. */
static const int16_t half_filter[RESAMPLE_TAPS / 2] = {
    -16, 0, 36, 75, 88, 45, -57, -180, -253, -202, 0, 294, 540, 568, 268,
    -321, -978, -1353, -1091, 0, 1829, 4012, 5966, 7114
};

/* The whole of it for the way up, by the place between two samples: what each
 * of the last samples counts there, the oldest first */
static const int16_t phases[RESAMPLE_RATIO][RESAMPLE_TAPS / RESAMPLE_RATIO] = {
    { 75, -180, 294, -321, 0, 7114,
      1829, -978, 540, -253, 88, -16 },
    { 36, -57, 0, 268, -1091, 5966,
      4012, -1353, 568, -202, 45, 0 },
    { 0, 45, -202, 568, -1353, 4012,
      5966, -1091, 268, 0, -57, 36 },
    { -16, 88, -253, 540, -978, 1829,
      7114, 0, -321, 294, -180, 75 },
};

static int clamp_sample(int value)
{
    return value < -32768 ? -32768 : value > 32767 ? 32767 : value;
}

static void copy_samples(int16_t *to, const int16_t *from, int count)
{
    for (int i = 0; i < count; i++)
        to[i] = from[i];
}

/* y = x - x' + 255/256 y': passes speech from about 7 Hz up */
static int without_offset(struct downsampler *state, int sample)
{
    state->level += (sample - state->previous) * 256 - state->level / 256;
    state->previous = sample;
    return clamp_sample(state->level / 256);
}

static int low_passed(const int16_t *from)
{
    int sum = 1 << 14;

    /* the filter is the same both ways: half the multiplications */
    for (int i = 0; i < RESAMPLE_TAPS / 2; i++)
        sum += half_filter[i] * (from[i] + from[RESAMPLE_TAPS - 1 - i]);
    return clamp_sample(sum >> 15);
}

void downsample(struct downsampler *state, const int16_t *from, int16_t *to,
                int count)
{
    enum { PAST = RESAMPLE_TAPS - RESAMPLE_RATIO };
    static int16_t line[PAST + RESAMPLE_RATIO * RESAMPLE_MAX];

    copy_samples(line, state->past, PAST);
    copy_samples(line + PAST, from, count * RESAMPLE_RATIO);
    for (int i = 0; i < count; i++)
        to[i] = without_offset(state, low_passed(line + i * RESAMPLE_RATIO));
    copy_samples(state->past, line + count * RESAMPLE_RATIO, PAST);
}

/* `from` has the last samples up to the one before the place */
static int between(const int16_t *from, const int16_t *weights)
{
    int sum = 1 << 12;

    for (int i = 0; i < RESAMPLE_TAPS / RESAMPLE_RATIO; i++)
        sum += weights[i] * from[i];
    return clamp_sample(sum >> 13);
}

void upsample(struct upsampler *state, const int16_t *from, int16_t *to,
              int count)
{
    enum { PAST = RESAMPLE_TAPS / RESAMPLE_RATIO - 1 };
    static int16_t line[PAST + RESAMPLE_MAX];

    copy_samples(line, state->past, PAST);
    copy_samples(line + PAST, from, count);
    for (int i = 0; i < count * RESAMPLE_RATIO; i++)
        to[i] = between(line + i / RESAMPLE_RATIO, phases[i % RESAMPLE_RATIO]);
    copy_samples(state->past, line + count, PAST);
}
