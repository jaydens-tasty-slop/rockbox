/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "samples.h"

static struct frame ring[SAMPLE_FRAMES];
static unsigned written;                /* frames, ever */

/* Since they were last taken */
static struct loudness new_loudness[CHANNELS];
static int new_frames;

union workspace workspace;

static void measure(const struct frame *frames, int count)
{
    for (int i = 0; i < CHANNELS; i++) {
        struct loudness loudness = new_loudness[i];
        for (int j = 0; j < count; j++) {
            int sample = frames[j].channel[i];
            loudness.squares += sample * sample;
            loudness.peak = MAX(loudness.peak, abs(sample));
        }
        new_loudness[i] = loudness;
    }
}

/* frames may be NULL, for silence; at most SAMPLE_FRAMES */
static void write_frames(const struct frame *frames, int count)
{
    while (count > 0) {
        int start = written % SAMPLE_FRAMES;
        int part = MIN(count, SAMPLE_FRAMES - start);

        if (frames) {
            memcpy(ring + start, frames, part * sizeof(*frames));
            frames += part;
        } else
            memset(ring + start, 0, part * sizeof(*frames));
        written += part;
        count -= part;
    }
}

void samples_append(const struct frame *frames, int count)
{
    int kept = MIN(count, SAMPLE_FRAMES);

    measure(frames, count);
    new_frames += count;
    write_frames(frames + count - kept, kept);
}

void samples_append_silence(int count)
{
    new_frames += count;
    write_frames(NULL, MIN(count, SAMPLE_FRAMES));
}

void samples_read(struct frame *frames, int count)
{
    rb->pcm_play_lock();                /* the music's interrupt appends */
    unsigned end = written;
    int start = (end - count) % SAMPLE_FRAMES;
    int before_end = MIN(count, SAMPLE_FRAMES - start);

    memcpy(frames, ring + start, before_end * sizeof(*frames));
    memcpy(frames + before_end, ring, (count - before_end) * sizeof(*frames));
    rb->pcm_play_unlock();
}

int samples_take_loudness(struct loudness loudness[CHANNELS])
{
    rb->pcm_play_lock();
    int count = new_frames;
    memcpy(loudness, new_loudness, sizeof(new_loudness));
    memset(new_loudness, 0, sizeof(new_loudness));
    new_frames = 0;
    rb->pcm_play_unlock();
    return count;
}
