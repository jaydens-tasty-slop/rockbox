/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "fft.h"
#include "sine.h"

/* The samples are taken as half as many complex numbers, the even ones real
 * and the odd ones imaginary; separate_reals() puts that right at the end. */
#define POINTS  (FFT_SAMPLES / 2)

static inline int32_t scaled(int32_t value, int factor)
{
    return ((int64_t)value * factor) >> 15;
}

/* value * e^(-2 pi i * step / SINE_STEPS) */
static inline struct bin turned(struct bin value, int cosine, int sine)
{
    return (struct bin){
        scaled(value.real, cosine) + scaled(value.imaginary, sine),
        scaled(value.imaginary, cosine) - scaled(value.real, sine),
    };
}

static void swap_bit_reversed(struct bin *data)
{
    int reversed = 0;

    for (int i = 1; i < POINTS; i++) {
        int bit = POINTS / 2;
        while (reversed & bit) {
            reversed ^= bit;
            bit /= 2;
        }
        reversed |= bit;
        if (i < reversed) {
            struct bin other = data[i];
            data[i] = data[reversed];
            data[reversed] = other;
        }
    }
}

/* All the butterflies of a stage that share one twiddle */
static void combine(struct bin *data, int first, int half)
{
    int step = first * (SINE_STEPS / 2 / half);
    int cosine = sine_step(step + SINE_STEPS / 4), sine = sine_step(step);

    for (int i = first; i < POINTS; i += 2 * half) {
        struct bin upper = data[i];
        struct bin lower = turned(data[i + half], cosine, sine);
        data[i].real = upper.real + lower.real;
        data[i].imaginary = upper.imaginary + lower.imaginary;
        data[i + half].real = upper.real - lower.real;
        data[i + half].imaginary = upper.imaginary - lower.imaginary;
    }
}

/* From the transform of (even samples + i * odd samples) to that of the
 * samples, a bin and its mirror at a time */
static void separate_reals(struct bin *data)
{
    struct bin mean = data[0];

    data[0].real = mean.real + mean.imaginary;
    data[0].imaginary = mean.real - mean.imaginary;

    for (int i = 1; i <= POINTS / 2; i++) {
        int step = i * (SINE_STEPS / FFT_SAMPLES);
        struct bin low = data[i], high = data[POINTS - i];
        struct bin even = { (low.real + high.real) / 2,
                            (low.imaginary - high.imaginary) / 2 };
        struct bin odd = { (low.imaginary + high.imaginary) / 2,
                           (high.real - low.real) / 2 };

        odd = turned(odd, sine_step(step + SINE_STEPS / 4), sine_step(step));
        data[i].real = even.real + odd.real;
        data[i].imaginary = even.imaginary + odd.imaginary;
        data[POINTS - i].real = even.real - odd.real;
        data[POINTS - i].imaginary = odd.imaginary - even.imaginary;
    }
}

void fft_real(int32_t *samples)
{
    struct bin *data = (struct bin *)samples;

    swap_bit_reversed(data);
    for (int half = 1; half < POINTS; half *= 2)
        for (int first = 0; first < half; first++)
            combine(data, first, half);
    separate_reals(data);
}
