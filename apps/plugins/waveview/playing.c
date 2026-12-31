/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "playing.h"
#include "recording.h"

enum play_state playing_state(void)
{
    int status = rb->audio_status();
    const struct mp3entry *track = rb->audio_current_track();

    if (!(status & AUDIO_STATUS_PLAY) || !track ||
        rb->strcmp(track->path, recording.path))
        return PLAY_NOTHING;
    return status & AUDIO_STATUS_PAUSE ? PLAY_PAUSED : PLAY_ON;
}

uint32_t playing_position(void)
{
    return rb->audio_current_track()->elapsed;
}

void playing_pause(void)
{
    rb->audio_pause();
}

/* A playlist of this file alone */
static bool make_playlist(void)
{
    return rb->warn_on_pl_erase() && rb->playlist_create(NULL, NULL) >= 0 &&
           rb->playlist_insert_track(NULL, recording.path,
                                     PLAYLIST_INSERT_LAST, false, true) >= 0;
}

#ifdef HAVE_SHARED_CODEC_PLUGIN_BUFFER

/* The decoder goes where this app is: leave word where to resume */
bool playing_start(uint32_t milliseconds)
{
    struct system_status *status = rb->global_status;

    if (!make_playlist())
        return false;
    status->resume_index = 0;
    status->resume_crc32 = rb->crc_32(recording.path,
                                      rb->strlen(recording.path), 0xffffffff);
    status->resume_elapsed = milliseconds;
    status->resume_offset = 0;
    return true;
}

#else

bool playing_start(uint32_t milliseconds)
{
    if (playing_state() != PLAY_NOTHING) {
        rb->audio_pre_ff_rewind();
        rb->audio_ff_rewind(milliseconds);
        rb->audio_resume();
    } else if (make_playlist())
        rb->playlist_start(0, milliseconds, 0);
    return false;
}

#endif
