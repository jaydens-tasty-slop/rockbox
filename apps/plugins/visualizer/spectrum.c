/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "spectrum.h"
#include "fft.h"
#include "level.h"
#include "samples.h"
#include "options.h"
#include "sine.h"
#include "source.h"
#include "fixedpoint.h"

/* The samples are 16 bits, and the transform takes 19 */
#define EXTRA_BITS      3
/* A full-scale sine's bin has a length of 2^15 * 2^EXTRA_BITS *
 * FFT_SAMPLES / 2 (before the window), and the power is its square */
#define FULL_SCALE_BITS (2 * (15 + EXTRA_BITS + FFT_BITS - 1))

/* Places in the spectrum are in 1/256 of a bin */
#define BIN(number)     ((number) * 256)

/* ---- the window ---- */

/* Sums of cosines, in 1/32768. A window lowers the level by its mean (the
 * first term); `loss` is that in tenths of a decibel. */
static const struct {
    int32_t terms[5];
    int loss;
} windows[] = {
    /* Hann */      { { 16384, -16384 }, 60 },
    /* Hamming */   { { 17695, -15073 }, 54 },
    /* Blackman */  { { 13763, -16384, 2621 }, 75 },
    /* Flat top */  { { 7064, -13653, 9084, -2739, 228 }, 133 },
};

/* From 0 to 1/32768 short of 1, for a sample of FFT_SAMPLES */
static int window_value(const int32_t *terms, int sample)
{
    int step = sample * (SINE_STEPS / FFT_SAMPLES);
    int value = terms[0];

    for (int i = 1; i < 5 && terms[i]; i++)
        value += terms[i] * sine_step(i * step + SINE_STEPS / 4) >> 15;
    return MIN(value, INT16_MAX);
}

/* ---- the transform ---- */

static struct bin *bins(void)
{
    return (struct bin *)workspace.samples;
}

/* All channels as one. This is done in place, from the end because a sample
 * can be larger than a frame. */
static void frames_to_samples(void)
{
    for (int i = FFT_SAMPLES - 1; i >= 0; i--) {
        struct frame frame = workspace.frames[i];
        int sum = frame.channel[0] + frame.channel[CHANNELS - 1];
        workspace.samples[i] = sum / 2;
    }
}

/* The window's second half is the mirror of its first */
static void apply_window(void)
{
    const int32_t *terms = windows[options.values[OPTION_WINDOW]].terms;
    int32_t *samples = workspace.samples;

    for (int i = 0; i < FFT_SAMPLES / 2; i++) {
        int value = window_value(terms, i), mirror = FFT_SAMPLES - 1 - i;
        samples[i] = samples[i] * value >> (15 - EXTRA_BITS);
        samples[mirror] = samples[mirror] * value >> (15 - EXTRA_BITS);
    }
}

void spectrum_update(void)
{
    samples_read(workspace.frames, SAMPLE_FRAMES);
    frames_to_samples();
    apply_window();
    rb->yield();
    fft_real(workspace.samples);
    rb->yield();
}

static uint64_t bin_power(int index)
{
    struct bin bin = bins()[index];

    return (int64_t)bin.real * bin.real +
           (int64_t)bin.imaginary * bin.imaginary;
}

static int level_in_bin(uint64_t power)
{
    return level_of_power(power, FULL_SCALE_BITS) +
           windows[options.values[OPTION_WINDOW]].loss;
}

/* ---- bands ---- */

static int highest_hertz(void)
{
    return MIN(HIGHEST_HERTZ, (int)source_rate() / 2);
}

static bool by_octaves(void)
{
    return options.values[OPTION_FREQUENCIES] == FREQUENCIES_LOGARITHMIC;
}

/* ln(highest / LOWEST_HERTZ), 16 bits of fraction */
static int octaves_shown(void)
{
    return fp16_log(highest_hertz() / LOWEST_HERTZ << 16);
}

int spectrum_position(int hertz)
{
    if (by_octaves())
        return fp16_log((hertz << 8) / LOWEST_HERTZ << 8) /
               (octaves_shown() / FULL_POSITION);
    return hertz * FULL_POSITION / highest_hertz();
}

/* The place in the spectrum where band `band` of `count` starts */
static int band_start(int band, int count, bool octaves)
{
    int64_t hertz;                      /* 16 bits of fraction */

    if (octaves)
        hertz = (int64_t)LOWEST_HERTZ *
                fp16_exp((int64_t)octaves_shown() * band / count);
    else
        hertz = ((int64_t)highest_hertz() << 16) * band / count;
    return (hertz * BIN(FFT_SAMPLES) / source_rate()) >> 16;
}

/* Between two bins: on the line that joins them */
static int level_at(int place)
{
    int index = MIN(place / BIN(1), FFT_BINS - 2);
    int below = level_in_bin(bin_power(index));
    int above = level_in_bin(bin_power(index + 1));

    return below + (above - below) * (place - BIN(index)) / BIN(1);
}

static int highest_level(int first_bin, int end_bin)
{
    uint64_t highest = 0;

    for (int i = first_bin; i < end_bin; i++)
        highest = MAX(highest, bin_power(i));
    return level_in_bin(highest);
}

static void measure_bands(int16_t *levels, int count, bool octaves)
{
    int start = band_start(0, count, octaves);

    for (int i = 0; i < count; i++) {
        int end = band_start(i + 1, count, octaves);
        int middle = level_at((start + end) / 2);
        /* a wide band is as loud as the loudest bin in it */
        int inside = highest_level((start + BIN(1) - 1) / BIN(1),
                                   MIN(end / BIN(1) + 1, FFT_BINS));
        levels[i] = end - start < BIN(1) ? middle : MAX(middle, inside);
        start = end;
    }
}

void spectrum_bands(int16_t *levels, int count)
{
    measure_bands(levels, count, by_octaves());
}

void spectrum_octave_bands(int16_t *levels, int count)
{
    measure_bands(levels, count, true);
}

/* ---- tones ---- */

static bool is_summit(int index)
{
    uint64_t power = bin_power(index);

    return power > bin_power(index - 1) && power >= bin_power(index + 1);
}

/* The place of the tone that makes a summit: the top of the parabola through
 * the three levels there */
static int summit_place(int index)
{
    int before = level_in_bin(bin_power(index - 1));
    int here = level_in_bin(bin_power(index));
    int after = level_in_bin(bin_power(index + 1));
    int curve = before - 2 * here + after;

    if (curve == 0)
        return BIN(index);
    return BIN(index) + (before - after) * BIN(1) / (2 * curve);
}

struct tone spectrum_strongest(void)
{
    int strongest = 2;

    for (int i = 2; i < FFT_BINS - 1; i++)
        if (bin_power(i) > bin_power(strongest))
            strongest = i;
    return (struct tone){
        .hertz = (int64_t)summit_place(strongest) * source_rate() /
                 BIN(FFT_SAMPLES),
        .level = level_in_bin(bin_power(strongest)),
    };
}

/* Below this the bins are wider than the notes are apart, and above it there
 * are more overtones than notes */
#define LOWEST_NOTE     180
#define HIGHEST_NOTE    2200

/* 0..NOTES - 1, 0 for C */
static int note_at(int place)
{
    /* C0 is 16.352 Hz; its place is in 1/256 of a 1/256 */
    int64_t lowest_c = 16352ll * BIN(FFT_SAMPLES) * 256 / 1000 / source_rate();
    int octaves = log2_of((int64_t)place << 8 << 16) - log2_of(lowest_c << 16);

    return ((octaves * NOTES + 128) >> 8) % NOTES;
}

void spectrum_notes(int16_t levels[NOTES])
{
    int first = LOWEST_NOTE * FFT_SAMPLES / source_rate();
    int last = MIN(HIGHEST_NOTE * FFT_SAMPLES / (int)source_rate(),
                   FFT_BINS - 2);

    for (int i = 0; i < NOTES; i++)
        levels[i] = SILENCE;
    for (int i = MAX(first, 1); i <= last; i++) {
        if (!is_summit(i))
            continue;
        int16_t *level = &levels[note_at(summit_place(i))];
        *level = MAX(*level, level_in_bin(bin_power(i)));
    }
}
