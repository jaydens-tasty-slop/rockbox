/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "sine.h"
#include "fixedpoint.h"

#define QUARTER (SINE_STEPS / 4)

static int16_t quarter[QUARTER + 1];

void sine_init(void)
{
    for (int i = 0; i <= QUARTER; i++) {
        unsigned long phase = i * (0x100000000ull / SINE_STEPS);
        long cosine_unused;
        quarter[i] = MIN(fp_sincos(phase, &cosine_unused) >> 16, SINE_ONE);
    }
    quarter[QUARTER] = SINE_ONE;
}

int sine_step(int step)
{
    int within = step & (2 * QUARTER - 1);
    int value = within <= QUARTER ? quarter[within]
                                  : quarter[2 * QUARTER - within];

    return step & (2 * QUARTER) ? -value : value;
}

int sine(int angle)
{
    const int step_size = FULL_TURN / SINE_STEPS;
    int step = (angle & (FULL_TURN - 1)) / step_size;
    int between = angle & (step_size - 1);
    int from = sine_step(step), to = sine_step(step + 1);

    return from + (to - from) * between / step_size;
}

int cosine(int angle)
{
    return sine(angle + FULL_TURN / 4);
}
