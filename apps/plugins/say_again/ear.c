/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ear.h"
#include "lib/ui/ui_numbers.h"

#if HAVE_EAR
#ifdef SIMULATOR
#include "sim_ear.h"
#endif

#define HALVING         2               /* two frames make a sample */
#define CHANNELS        2
#define BLOCK_FRAMES    (PHRASE_BLOCK * HALVING)
#define BLOCKS          4
#define WANTED_RATE     44100

int ear_rate(void)
{
    int index = rb->round_value_to_list32(WANTED_RATE, rb->rec_freq_sampr,
                                          REC_NUM_FREQ, false);

    return rb->rec_freq_sampr[index] / HALVING;
}

#ifndef SIMULATOR

typedef int16_t block_t[BLOCK_FRAMES * CHANNELS];
_Static_assert(BLOCKS * sizeof(block_t) + 512 <= EAR_MEMORY, "EAR_MEMORY");

static block_t *blocks;
/* Blocks filled and blocks used, since the start. The one that is being
 * filled is `filled` % BLOCKS. */
static volatile unsigned filled;
static unsigned used;
static struct { int input, output; } filter;

void ear_init(void *memory)
{
    blocks = (block_t *)CACHEALIGN_UP((uintptr_t)memory);
}

/* A block is full: go on with the next. If that one has not been used yet
 * the same is filled again, and what was in it is lost. */
static void block_full(void **start, size_t *size)
{
    if (filled - used < BLOCKS - 1)
        filled++;
    *start = blocks[filled % BLOCKS];
    *size = sizeof(blocks[0]);
}

void ear_open(void)
{
    rb->audio_set_output_source(AUDIO_SRC_PLAYBACK);
    rb->audio_set_input_source(AUDIO_SRC_MIC, SRCF_RECORDING);
    rb->mixer_set_frequency((ear_rate() * HALVING) | SAMPR_TYPE_REC);
    rb->pcm_init_recording();
    rb->audio_set_recording_gain(rb->global_settings->rec_mic_gain,
                                 rb->global_settings->rec_mic_gain,
                                 AUDIO_GAIN_MIC);
    filled = used = 0;
    filter.input = filter.output = 0;
    rb->pcm_record_data(block_full, NULL, blocks[0], sizeof(blocks[0]));
}

/* The output stays at the rate of the recording, for what is said next: some
 * players hang when it changes between 44.1 and 48 kHz */
void ear_close(void)
{
    rb->pcm_stop_recording();
    rb->pcm_close_recording();
    rb->audio_set_input_source(AUDIO_SRC_PLAYBACK, SRCF_PLAYBACK);
    rb->audio_set_output_source(AUDIO_SRC_PLAYBACK);
}

/* Takes away the constant part, and rumble below a voice */
static int without_rumble(int input)
{
    int output = input - filter.input + filter.output * 62 / 64;

    filter.input = input;
    filter.output = output;
    return ui_clamp(output, -INT16_MAX, INT16_MAX);
}

bool ear_read(int16_t samples[PHRASE_BLOCK])
{
    if (used == filled)
        return false;

    const int16_t *frame = blocks[used % BLOCKS];
    for (int i = 0; i < PHRASE_BLOCK; i++, frame += HALVING * CHANNELS)
        samples[i] = without_rumble((frame[0] + frame[CHANNELS]) / HALVING);
    used++;
    return true;
}

#else /* a simulator has no microphone: it hears a file */

static long heard_until;                /* a tick */

void ear_init(void *memory)
{
    (void)memory;
}

void ear_open(void)
{
    heard_until = *rb->current_tick;
}

void ear_close(void)
{
}

bool ear_read(int16_t samples[PHRASE_BLOCK])
{
    int block_ticks = PHRASE_BLOCK * HZ / ear_rate();

    if (TIME_BEFORE(*rb->current_tick, heard_until + block_ticks))
        return false;
    heard_until += block_ticks;
    sim_ear_read(samples, PHRASE_BLOCK);
    return true;
}
#endif
#endif /* HAVE_EAR */
