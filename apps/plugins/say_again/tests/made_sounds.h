/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Sounds for the tests to hear and what they hear of others */
#ifndef MADE_SOUNDS_H
#define MADE_SOUNDS_H

#include <math.h>
#include <stdint.h>
#include <stdlib.h>

/* A vowel: a buzz of `hertz`, whose mean loudness is about 0.4 of `peak` */
static inline double vowel(double hertz, double seconds, double peak)
{
    double angle = 2 * M_PI * hertz * seconds;

    return peak * (0.62 * sin(angle) + 0.3 * sin(2 * angle) +
                   0.15 * sin(3 * angle));
}

static inline double hiss(double peak)
{
    return peak * (rand() / (RAND_MAX / 2.0) - 1);
}

static inline double mean_loudness(const int16_t *samples, int count)
{
    double sum = 0;

    for (int i = 0; i < count; i++)
        sum += abs(samples[i]);
    return count ? sum / count : 0;
}

static inline int peak_of(const int16_t *samples, int count)
{
    int peak = 0;

    for (int i = 0; i < count; i++)
        peak = abs(samples[i]) > peak ? abs(samples[i]) : peak;
    return peak;
}

/* The pitch: the distance at which the sound is most like itself */
static inline double pitch_of(const int16_t *samples, int count, int rate)
{
    double most_alike = 0;
    int best = 1;

    for (int lag = rate / 600; lag < rate / 60; lag++) {
        double alike = 0;
        for (int i = 0; i < count - rate / 60; i++)
            alike += (double)samples[i] * samples[i + lag];
        /* two periods are as good as one, or a little better */
        if (alike > most_alike * (lag > best * 3 / 2 ? 1.1 : 1)) {
            most_alike = alike;
            best = lag;
        }
    }
    return (double)rate / best;
}

#endif
