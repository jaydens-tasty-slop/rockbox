/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A table of sines, for the transform and for things that turn. */
#ifndef VISUALIZER_SINE_H
#define VISUALIZER_SINE_H

#include "samples.h"

#define SINE_STEPS      SAMPLE_FRAMES   /* in a circle: what the FFT needs */
#define SINE_ONE        32767
#define FULL_TURN       65536           /* angles for sine() and cosine() */
#define DEGREES(n)      ((n) * FULL_TURN / 360)

void sine_init(void);
/* `step` of SINE_STEPS, any whole number; -SINE_ONE..SINE_ONE */
int sine_step(int step);
int sine(int angle);
int cosine(int angle);

#endif
