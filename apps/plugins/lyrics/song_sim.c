/* SPDX-License-Identifier: GPL-2.0-or-later */
/* song.h for the simulator of a player that can't play a song under an app
 * (follows_music.h): a clock runs in its place, to see the screens at that size.
 * Without the test songs' list there is no song, as on the player. */
#include "song.h"
#include "song_sim.h"

static int track;                       /* in the list */
static bool is_paused, is_there;
static int32_t position;
static long updated_at;

/* false: the list ends before it */
static bool read_path(int number, char *path, int size)
{
    int list = rb->open(TEST_PLAYLIST, O_RDONLY);
    bool is_found = list >= 0;

    for (int i = 0; is_found && i <= number; i++)
        is_found = rb->read_line(list, path, size) > 0;
    if (list >= 0)
        rb->close(list);
    return is_found;
}

enum song_state song_state(void)
{
    if (!is_there)
        return SONG_STOPPED;
    return is_paused ? SONG_PAUSED : SONG_PLAYING;
}

static bool open_track(void)
{
    static struct mp3entry entry;
    char path[MAX_PATH];
    int file;

    is_there = read_path(track, path, sizeof(path));
    if (!is_there)
        return false;
    file = rb->open(path, O_RDONLY);
    if (file < 0 || !rb->get_metadata(&entry, file, path)) {
        is_there = false;
        return false;
    }
    rb->close(file);
    song_describe(path, &entry);
    position = 0;
    updated_at = *rb->current_tick;
    return true;
}

bool song_update(void)
{
    static int shown = -1;
    long now = *rb->current_tick;

    if (shown != track) {
        shown = track;
        return open_track();
    }
    if (!is_paused)
        position += (now - updated_at) * 1000 / HZ;
    updated_at = now;
    if (is_there && position > song.length)
        track++;
    return false;
}

int32_t song_position(void)
{
    return position;
}

void song_resume_last(void)
{
}

void song_pause(bool pause)
{
    is_paused = pause;
}

void song_seek(int32_t to)
{
    position = MAX(to, 0);
    updated_at = *rb->current_tick;
}

void song_next(void)
{
    track++;
}

void song_previous(void)
{
    if (position < 3000 && track > 0)
        track--;
    else
        song_seek(0);
}
