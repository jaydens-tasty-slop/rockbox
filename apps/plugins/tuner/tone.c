/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "plugin.h"
#include "fixedpoint.h"
#include "tone.h"

#define CHANNEL         PCM_MIXER_CHAN_PLAYBACK
#define CHUNK_FRAMES    256
#define WAVE_BITS       8               /* one period in 256 steps */
#define WAVE_SIZE       (1 << WAVE_BITS)
#define FULL_LEVEL      1024
#define FADE_FRAMES     2048            /* in, so that it doesn't click */

static int16_t wave[WAVE_SIZE + 1];     /* the first step once more at the end */
static int16_t chunk[CHUNK_FRAMES * 2];
static uint32_t phase, step;            /* 2^32 is one period */
static int frames_played;

/* The overtones let a small speaker give a low string's note, and an ear find
 * it: it hears the note even if only they come through */
static void make_wave(void)
{
    static const int16_t strengths[] = { 9000, 5000, 3000, 1800, 1000 };
    long cosine;

    for (int i = 0; i <= WAVE_SIZE; i++) {
        int64_t sum = 0;
        for (int partial = 0; partial < (int)ARRAYLEN(strengths); partial++) {
            uint32_t angle = (uint32_t)i * (partial + 1) << (32 - WAVE_BITS);
            sum += (int64_t)strengths[partial] * fp_sincos(angle, &cosine);
        }
        wave[i] = sum >> 31;
    }
}

static int next_sample(void)
{
    int index = phase >> (32 - WAVE_BITS);
    int between = (phase >> (32 - WAVE_BITS - 8)) & 0xff;

    phase += step;
    return wave[index] + (wave[index + 1] - wave[index]) * between / 256;
}

static void get_more(const void **start, size_t *size)
{
    for (int i = 0; i < CHUNK_FRAMES; i++) {
        int level = MIN(frames_played * FULL_LEVEL / FADE_FRAMES, FULL_LEVEL);
        int sample = next_sample() * level / FULL_LEVEL;
        chunk[2 * i] = chunk[2 * i + 1] = sample;
        if (level < FULL_LEVEL)
            frames_played++;
    }
    *start = chunk;
    *size = sizeof(chunk);
}

void tone_start(int millihertz)
{
    static const struct mixer_play_cbs callbacks = { .get_more = get_more };

    make_wave();
    rb->mixer_channel_stop(CHANNEL);
    phase = 0;
    frames_played = 0;
    step = ((uint64_t)millihertz << 32) / 1000 / rb->mixer_get_frequency();
    rb->pcmbuf_fade(false, true);       /* the channel is not muted */
    rb->mixer_channel_play_data(CHANNEL, &callbacks, NULL, 0);
}

void tone_stop(void)
{
    rb->mixer_channel_stop(CHANNEL);
}
