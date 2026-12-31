/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "listener.h"
#include "lib/ui/ui.h"
#ifdef SIMULATOR
#include "test_sound.h"
#endif

#define BLOCK_FRAMES    1024            /* 23 ms at 44.1 kHz */
#define BLOCKS          4
#define CHANNELS        2
#define WANTED_RATE     44100

#ifdef HAVE_MIC_IN
#define INPUT           AUDIO_SRC_MIC
#define GAIN_TYPE       AUDIO_GAIN_MIC
#else
#define INPUT           AUDIO_SRC_LINEIN
#define GAIN_TYPE       AUDIO_GAIN_LINEIN
#endif

static int16_t mono[BLOCK_FRAMES];

#ifndef SIMULATOR

typedef int16_t block_t[BLOCK_FRAMES * CHANNELS];
/* Not in the music's memory: beside a large theme that is too small, or none */
static block_t blocks[BLOCKS] CACHEALIGN_ATTR;
/* Blocks filled and blocks used, since the start. The one that is being
 * filled is `filled` % BLOCKS. */
static volatile unsigned filled;
static unsigned used;

/* A block is full: go on with the next. If that one has not been used yet
 * the same is filled again, and what was in it is lost. */
static void block_full(void **start, size_t *size)
{
    if (filled - used < BLOCKS - 1)
        filled++;
    *start = blocks[filled % BLOCKS];
    *size = sizeof(blocks[0]);
}

static unsigned recording_rate(void)
{
    int index = rb->round_value_to_list32(WANTED_RATE, rb->rec_freq_sampr,
                                          REC_NUM_FREQ, false);

    return rb->rec_freq_sampr[index];
}

void listener_start(void)
{
    unsigned rate = recording_rate();

    rb->audio_set_output_source(AUDIO_SRC_PLAYBACK);
    rb->audio_set_input_source(INPUT, SRCF_RECORDING);
    rb->mixer_set_frequency(rate | SAMPR_TYPE_REC);
    rb->pcm_init_recording();
    pitch_reset(rate);
    filled = used = 0;
    rb->pcm_record_data(block_full, NULL, blocks[0], sizeof(blocks[0]));
}

void listener_stop(void)
{
    rb->pcm_stop_recording();
    rb->pcm_close_recording();
    rb->mixer_set_frequency(HW_SAMPR_RESET | SAMPR_TYPE_REC);
    rb->audio_set_input_source(AUDIO_SRC_PLAYBACK, SRCF_PLAYBACK);
    rb->audio_set_output_source(AUDIO_SRC_PLAYBACK);
}

void listener_set_gain(int gain)
{
    rb->audio_set_recording_gain(gain, gain, GAIN_TYPE);
}

/* The next full block's left channel; false: none is full */
static bool next_block(void)
{
    if (used == filled)
        return false;
    const int16_t *block = blocks[used % BLOCKS];
    for (int i = 0; i < BLOCK_FRAMES; i++)
        mono[i] = block[i * CHANNELS];
    used++;
    return true;
}

#else /* a simulator has no microphone: it hears made-up tones */

static long heard_until;                /* a tick */

void listener_start(void)
{
    pitch_reset(WANTED_RATE);
    heard_until = *rb->current_tick;
}

void listener_stop(void)
{
}

void listener_set_gain(int gain)
{
    (void)gain;
}

static bool next_block(void)
{
    int due = (*rb->current_tick - heard_until) * (WANTED_RATE / HZ);

    if (due < BLOCK_FRAMES)
        return false;
    heard_until += BLOCK_FRAMES * HZ / WANTED_RATE;
    test_sound_read(mono, BLOCK_FRAMES, WANTED_RATE);
    return true;
}
#endif

void listener_init(void)
{
    rb->audio_stop();
    ui_log("music stopped");
}

bool listener_hear(int quietest, struct pitch *pitch)
{
    bool any = false;

    for (int i = 0; i < BLOCKS && next_block(); i++) {
        pitch_feed(mono, BLOCK_FRAMES);
        any = true;
    }
    if (any)
        *pitch = pitch_detect(quietest);
    return any;
}
