/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "song.h"
#include "song_sim.h"
#include "lib/ui/ui_numbers.h"

#define SMALL_ERROR     300     /* ms: more is a jump, not the player's steps */
#define RESTART_TIME    3000    /* so long into a song, "previous" restarts it */

/* The player moves its position on in steps of some 20 to 100 ms. This one
 * moves with the clock and is drawn towards the player's. */
static int32_t position;                /* ms */
static long updated_at;                 /* tick */

enum song_state song_state(void)
{
    int status = rb->audio_status();

    if (!(status & AUDIO_STATUS_PLAY))
        return SONG_STOPPED;
    return status & AUDIO_STATUS_PAUSE ? SONG_PAUSED : SONG_PLAYING;
}

static void update_position(int32_t player_position)
{
    long now = *rb->current_tick;

    if (song_state() == SONG_PLAYING)
        position += (now - updated_at) * 1000 / HZ;
    updated_at = now;

    int32_t error = player_position - position;
    if (abs(error) > SMALL_ERROR)
        position = player_position;
    else
        position += error / 8;
}

/* While the player skips, it names the old track, the new one and the old
 * one again: a change counts once it has lasted */
#define CHANGE_LASTS    (HZ / 4)
static bool has_lasted(bool is_change)
{
    static long since;
    static bool was_change;

    if (!was_change)
        since = *rb->current_tick;
    was_change = is_change;
    return is_change && TIME_AFTER(*rb->current_tick, since + CHANGE_LASTS);
}

/* A track's title can come later than its path */
static bool is_another(const struct mp3entry *entry)
{
    const char *title = entry->title ? entry->title : "";

    if (rb->strcmp(entry->path, song.path))
        return true;
    return title[0] && rb->strncmp(title, song.title,
                                   sizeof(song.title) - 1);
}

bool song_update(void)
{
    const struct mp3entry *entry = rb->audio_current_track();

    sim_play_test_songs();
    if (song_state() == SONG_STOPPED || !entry || !entry->path[0])
        return false;
    bool changes = is_another(entry);
    if (has_lasted(changes) || (changes && !song.path[0])) {
        song_describe(entry->path, entry);
        update_position(entry->elapsed);
        return true;
    }
    if (changes)
        return false;
    song.length = entry->length;
    update_position(entry->elapsed);
    return false;
}

int32_t song_position(void)
{
    return position;
}

/* ---- */

void song_resume_last(void)
{
    const struct system_status *status = rb->global_status;

    if (status->resume_index >= 0 && rb->playlist_resume() >= 0)
        rb->playlist_resume_track(status->resume_index, status->resume_crc32,
                                  status->resume_elapsed,
                                  status->resume_offset);
}

void song_pause(bool pause)
{
    if (pause)
        rb->audio_pause();
    else
        rb->audio_resume();
}

void song_seek(int32_t to)
{
    to = ui_clamp(to, 0, song.length - 1000);
    rb->audio_pre_ff_rewind();
    rb->audio_ff_rewind(to);
    position = to;
    updated_at = *rb->current_tick;
}

void song_next(void)
{
    rb->audio_next();
}

void song_previous(void)
{
    if (position < RESTART_TIME)
        rb->audio_prev();
    else
        song_seek(0);
}
