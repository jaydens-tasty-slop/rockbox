/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "sound.h"
#include "sim_microphone.h"
#include "test_signal.h"

#define SOUND_HZ        44100
#define BLOCK           128     /* frames, 2.9 ms */

/* Mono samples between an interrupt and the plugin. One side only adds and
 * the other only takes, so neither locks. They have to last while the screen
 * is drawn, when nobody comes by here. */
struct ring
{
    int16_t *samples;
    unsigned size;                      /* a power of two */
    volatile unsigned added, taken;     /* they wrap */
};

static int16_t microphone_samples[4096];        /* 93 ms */
static int16_t speaker_samples[4096];           /* 93 ms */
static struct ring microphone = {
    .samples = microphone_samples, .size = ARRAYLEN(microphone_samples),
};
static struct ring speaker = {
    .samples = speaker_samples, .size = ARRAYLEN(speaker_samples),
};
static bool is_open;

static int ring_count(const struct ring *ring)
{
    return ring->added - ring->taken;
}

static int ring_room(const struct ring *ring)
{
    return ring->size - ring_count(ring);
}

static int16_t *ring_at(const struct ring *ring, unsigned position)
{
    return &ring->samples[position & (ring->size - 1)];
}

/* ---- The microphone ---- */

#if defined(HAVE_RECORDING) && !defined(SIMULATOR)

static int16_t recorded[2][2 * BLOCK] MEM_ALIGN_ATTR;
static int recording_to;

/* From the interrupt: keep it short. The microphone is mono on both sides. */
static void block_recorded(void **start, size_t *size)
{
    const int16_t *from = recorded[recording_to];

    if (ring_room(&microphone) >= BLOCK)
    {
        for (unsigned i = 0; i < BLOCK; i++)
            *ring_at(&microphone, microphone.added + i)
                = TALKIE_TEST ? test_sample() : from[2 * i];
        microphone.added += BLOCK;
    }
    recording_to ^= 1;
    *start = recorded[recording_to];
    *size = sizeof(recorded[0]);
}

static void open_microphone(void)
{
    int gain = rb->global_settings->rec_mic_gain;

    rb->audio_set_output_source(AUDIO_SRC_PLAYBACK);
    rb->audio_set_input_source(AUDIO_SRC_MIC, SRCF_RECORDING);
    rb->audio_set_recording_gain(gain, gain, AUDIO_GAIN_MIC);
    rb->mixer_set_frequency(SOUND_HZ | SAMPR_TYPE_REC);
    rb->pcm_init_recording();           /* it stops the mixer */
}

static void start_recording(void)
{
    rb->pcm_record_data(block_recorded, NULL, recorded[recording_to],
                        sizeof(recorded[0]));
}

static void close_microphone(void)
{
    rb->pcm_stop_recording();
    rb->pcm_close_recording();
    rb->audio_set_input_source(AUDIO_SRC_PLAYBACK, SRCF_PLAYBACK);
}

static void feed_microphone(void) { }

#elif defined(SIMULATOR)

static void open_microphone(void)
{
    rb->mixer_set_frequency(SOUND_HZ);
    sim_microphone_open();
}

static void start_recording(void) { }

static void close_microphone(void)
{
    sim_microphone_close();
}

/* The simulator has no recording: a file plays the part */
static void feed_microphone(void)
{
    int16_t sample;

    while (ring_room(&microphone) > 0 && sim_microphone_next(&sample))
        *ring_at(&microphone, microphone.added++)
            = TALKIE_TEST ? test_sample() : sample;
}

#else   /* it can only listen */

static void open_microphone(void) { rb->mixer_set_frequency(SOUND_HZ); }
static void start_recording(void) { }
static void close_microphone(void) { }
static void feed_microphone(void) { }

#endif

bool sound_read(int16_t *samples, int count)
{
    feed_microphone();
    if (ring_count(&microphone) < count)
        return false;
    for (int i = 0; i < count; i++)
        samples[i] = *ring_at(&microphone, microphone.taken + i);
    microphone.taken += count;
    return true;
}

/* ---- The speaker ---- */

/* From the interrupt */
static void next_block(const void **start, size_t *size)
{
    static int16_t blocks[2][2 * BLOCK] MEM_ALIGN_ATTR;
    static int filling;
    int available = MIN(ring_count(&speaker), BLOCK);

    filling ^= 1;                       /* the other may still be playing */
    int16_t *to = blocks[filling];
    for (int i = 0; i < BLOCK; i++)
    {
        int sample = i < available ? *ring_at(&speaker, speaker.taken + i) : 0;
        test_heard(sample);
        to[2 * i] = to[2 * i + 1] = sample;
    }
    speaker.taken += available;
    *start = to;
    *size = sizeof(blocks[0]);
}

static void open_speaker(void)
{
    static const struct mixer_play_cbs callbacks = { .get_more = next_block };

    rb->mixer_channel_set_amplitude(PCM_MIXER_CHAN_PLAYBACK, MIX_AMP_UNITY);
    rb->mixer_channel_play_data(PCM_MIXER_CHAN_PLAYBACK, &callbacks, NULL, 0);
}

void sound_play(const int16_t *samples, int count)
{
    count = MIN(count, ring_room(&speaker));
    for (int i = 0; i < count; i++)
        *ring_at(&speaker, speaker.added + i) = samples[i];
    speaker.added += count;
}

int sound_queued(void)
{
    return ring_count(&speaker);
}

/* ---- */

void sound_open(void)
{
    sound_flush();
    if (is_open)
        return;
    rb->audio_stop();
    open_microphone();
    open_speaker();         /* the mixer doesn't start while recording runs */
    start_recording();
    is_open = true;
}

void sound_flush(void)
{
    feed_microphone();
    microphone.taken = microphone.added;
}

void sound_close(void)
{
    if (!is_open)
        return;
    rb->mixer_channel_stop(PCM_MIXER_CHAN_PLAYBACK);
    close_microphone();
    rb->mixer_set_frequency(HW_SAMPR_DEFAULT);
    is_open = false;
}
