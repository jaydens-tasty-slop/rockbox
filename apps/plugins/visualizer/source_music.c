/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The music, as the mixer plays it.
 *
 * The mixer takes the music in chunks and says how far into one it is. What
 * has been played of a chunk is copied at each update, and the rest when the
 * mixer goes on to the next one: at that moment, in its interrupt, because
 * afterwards the decoder writes over it. */
#include "source.h"
#include "samples.h"
#include "lib/ui/ui_path.h"
#include "lib/ui/ui_texts.h"
#include "plugintexts/visualizer.h"

#define MUSIC PCM_MIXER_CHAN_PLAYBACK

/* What is not copied yet of the chunk that is playing; NULL: no chunk */
static const struct frame *chunk_rest, *chunk_end;

static void chunk_started(const void *start, size_t size)
{
    if (chunk_rest)
        samples_append(chunk_rest, chunk_end - chunk_rest);
    chunk_rest = start;
    chunk_end = chunk_rest + size / sizeof(struct frame);
}

/* The frame that plays now, or NULL */
static const struct frame *playing_frame(void)
{
    int waiting;

    return rb->mixer_channel_get_buffer(MUSIC, &waiting);
}

static void copy_played(void)
{
    rb->pcm_play_lock();
    const struct frame *now = playing_frame();
    if (!now)
        chunk_rest = NULL;
    else if (chunk_rest && now >= chunk_rest && now <= chunk_end) {
        samples_append(chunk_rest, now - chunk_rest);
        chunk_rest = now;
    }
    rb->pcm_play_unlock();
}

void source_open(void)
{
    static const struct mixer_buffer_cbs callbacks = {
        .next_buffer = chunk_started,
    };

#ifdef SIMULATOR
    sim_play_test_music();
#endif
    rb->mixer_channel_set_buffer_hook(MUSIC, &callbacks);
}

void source_close(void)
{
    rb->mixer_channel_set_buffer_hook(MUSIC, NULL);
}

enum source_state source_update(int elapsed)
{
    enum channel_status status = rb->mixer_channel_status(MUSIC);

    if (status == CHANNEL_PLAYING) {
        copy_played();
        return SOURCE_PLAYING;
    }
    samples_append_silence(source_rate() * elapsed / HZ);
    if (status == CHANNEL_PAUSED || rb->audio_status())
        return SOURCE_PAUSED;
    return SOURCE_NOTHING;
}

unsigned source_rate(void)
{
    return rb->mixer_get_frequency();
}

const char *source_title(void)
{
    struct mp3entry *track = rb->audio_current_track();

    if (!track || !rb->audio_status())
        return ui_tr(VISUALIZER_RADIO); /* it plays, and it isn't a file */
    if (track->title && track->title[0])
        return track->title;
    return path_name(track->path);
}

const char *source_detail(void)
{
    struct mp3entry *track = rb->audio_current_track();

    if (!track || !rb->audio_status() || !track->artist)
        return "";
    return track->artist;
}
