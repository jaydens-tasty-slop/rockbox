/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the sounds made here are made of. */
#include "midi.h"
#include "fixedpoint.h"

#define TABLE_BITS 10
#define TABLE_SIZE (1 << TABLE_BITS)

static int16_t sine[TABLE_SIZE];
static uint32_t noise;

void waves_start(void)
{
    long cosine;

    noise = 1;
    if (sine[TABLE_SIZE / 4])
        return;
    for (uint32_t i = 0; i < TABLE_SIZE; i++)
        sine[i] = fp_sincos(i << (32 - TABLE_BITS), &cosine) >> 16;
}

int wave_sine(uint32_t phase)
{
    return sine[phase >> (32 - TABLE_BITS)];
}

/* The same noise every time: no use for true chance */
int wave_noise(void)
{
    noise = noise * 1664525 + 1013904223;
    return (int32_t)noise >> 16;
}

int wave_fade(int half_time)
{
    /* 65536 x ln 2 x the block's length in ms */
    const int for_one_ms = 45426 * 1000 / WAVE_RATE * WAVE_BLOCK;

    return half_time ? MAX(65536 - for_one_ms / half_time, 0) : 65536;
}

struct GWaveform *wave_new(int size, int frequency)
{
    struct GWaveform *wave = memory_take(sizeof(*wave));
    int16_t *data = memory_take((size + WAVE_PAD) * sizeof(*data));

    if (!wave || !data)
        return NULL;
    memset(wave, 0, sizeof(*wave));
    memset(data + size, 0, WAVE_PAD * sizeof(*data));
    wave->numSamples = size + WAVE_PAD;
    wave->sampRate = WAVE_RATE;
    wave->rootFreq = frequency;
    wave->highFreq = UINT32_MAX;
    wave->data = data;
    return wave;
}

/* Nothing looks beyond the waves there are, and room for 255 takes 1 KB */
struct GPatch *patch_new(int waves)
{
    size_t size = offsetof(struct GPatch, waveforms) +
                  waves * sizeof(struct GWaveform *);
    struct GPatch *patch = memory_take(size);

    return patch ? memset(patch, 0, size) : NULL;
}

void wave_store(struct GWaveform *wave, int at, const int32_t *block,
                int count)
{
    for (int i = 0; i < count; i++)
        wave->data[at + i] = ui_clamp(block[i], INT16_MIN, INT16_MAX);
}
