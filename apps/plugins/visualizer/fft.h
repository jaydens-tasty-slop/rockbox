/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A Fourier transform of real samples, in place and in integers.
 *
 * It works in 32 bits with 16-bit twiddles. Samples of up to 19 bits can grow
 * by the size of the transform without overflow, so nothing is scaled down on
 * the way and quiet sounds are not lost beside loud ones. */
#ifndef VISUALIZER_FFT_H
#define VISUALIZER_FFT_H

#include "samples.h"

#define FFT_BITS        SAMPLE_BITS
#define FFT_SAMPLES     (1 << FFT_BITS)
#define FFT_BINS        (FFT_SAMPLES / 2)

struct bin { int32_t real, imaginary; };

/* `data` holds FFT_SAMPLES samples, and afterwards FFT_BINS bins. Bin 0 is
 * the mean (its imaginary part is the highest frequency's). A sine of
 * amplitude A in the middle of a bin gives a length of A * FFT_SAMPLES / 2. */
void fft_real(int32_t *data);

#endif
