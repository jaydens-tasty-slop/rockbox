/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "speaker.h"

/* The mixer adds this channel to the music; voice has its own */
#ifndef HAVE_HARDWARE_BEEP
#define CHANNEL         PCM_MIXER_CHAN_BEEP
#else
#define CHANNEL         PCM_MIXER_CHAN_VOICE
#endif

#define CHUNK_FRAMES    256
#define FRAME_BYTES     (2 * (int)sizeof(int16_t))
#define REMEMBERED      64      /* chunks, a third of a second: longer than
                                 * from here to the ear */

static speaker_source source;
static int16_t mono[CHUNK_FRAMES], chunk[CHUNK_FRAMES * 2];
static volatile bool fading, ended;
static unsigned chunks_made;
static volatile long started;
static uint8_t loudness[REMEMBERED];    /* of the last chunks, 0..100 */

int speaker_rate(void)
{
    return rb->mixer_get_frequency();
}

static void note_loudness(int count)
{
    int sum = 0;

    for (int i = 0; i < count; i++)
        sum += abs(mono[i]);
    loudness[chunks_made++ % REMEMBERED] =
        MIN(sum / CHUNK_FRAMES / 60, 100);
}

static void fade_out(int count)
{
    for (int i = 0; i < count; i++)
        mono[i] = mono[i] * (count - i) / count;
}

static void get_more(const void **start, size_t *size)
{
    if (ended)
        return;                         /* gives nothing: the channel stops */

    if (chunks_made == 0)
        started = *rb->current_tick;
    int count = source(mono, CHUNK_FRAMES);
    if (fading)
        fade_out(count);
    ended = fading || count < CHUNK_FRAMES;
    memset(mono + count, 0, (CHUNK_FRAMES - count) * sizeof(mono[0]));
    note_loudness(CHUNK_FRAMES);
    for (int i = 0; i < CHUNK_FRAMES; i++)
        chunk[2 * i] = chunk[2 * i + 1] = mono[i];
    *start = chunk;
    *size = sizeof(chunk);
}

void speaker_play(speaker_source new_source)
{
    static const struct mixer_play_cbs callbacks = { .get_more = get_more };

    speaker_stop();
    source = new_source;
    fading = ended = false;
    chunks_made = 0;
    memset(loudness, 0, sizeof(loudness));
    rb->mixer_channel_set_amplitude(CHANNEL, MIX_AMP_UNITY);
    rb->mixer_channel_play_data(CHANNEL, &callbacks, NULL, 0);
}

long speaker_started(void)
{
    return started;
}

bool speaker_is_on(void)
{
    return rb->mixer_channel_status(CHANNEL) != CHANNEL_STOPPED;
}

void speaker_stop(void)
{
    enum { LONGEST_WAIT = HZ / 10 };

    fading = true;
    for (int i = 0; i < LONGEST_WAIT && speaker_is_on(); i++)
        rb->sleep(1);
    rb->mixer_channel_stop(CHANNEL);
}

/* The chunk that is in the ear now was made some time ago */
int speaker_loudness(void)
{
    int waiting = rb->mixer_channel_get_bytes_waiting(CHANNEL) / FRAME_BYTES;
    int late = waiting + MIX_FRAME_SAMPLES / 2;

#ifdef HAVE_BLUETOOTH
    late += speaker_rate() / 1000 * rb->pcm_sink_latency_ms();
#endif
    if (!speaker_is_on())
        return 0;
    late = MIN(late / CHUNK_FRAMES, REMEMBERED - 2);
    return loudness[(chunks_made - 1 - late) % REMEMBERED]; /* 0 before it */
}
