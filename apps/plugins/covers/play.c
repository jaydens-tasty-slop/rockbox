/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "play.h"
#include "songs.h"
#include "lib/ui/ui_texts.h"

static struct playlist_track_info info;

/* ---- playlists ---- */

/* Add all songs of the album: the first at one place of the playlist's, each
 * other one at the next. Returns how many. */
static int insert_songs(int first_position, int next_position)
{
    int added = 0;

    for (int row = 0; row < song_count(); row++) {
        const char *path = song_path(row);

        if (path &&
            rb->playlist_insert_track(NULL, path, added == 0 ? first_position
                                      : next_position, false, false) >= 0)
            added++;
        rb->yield();
    }
    rb->playlist_sync(NULL);
    return added;
}

static void say_wait(void)
{
    if (song_count() > 40)
        rb->splash(0, ui_tr_id(LANG_WAIT));
}

static bool make_playlist(void)
{
    say_wait();
    return song_count() > 0 && rb->playlist_create(NULL, NULL) >= 0 &&
           insert_songs(PLAYLIST_INSERT_LAST, PLAYLIST_INSERT_LAST) > 0;
}

/* After a restart the last playlist is still to be loaded */
static bool has_playlist(void)
{
    return rb->playlist_amount() > 0 || rb->playlist_resume() != -1;
}

int add_album(bool next)
{
    if (!has_playlist() && rb->playlist_create(NULL, NULL) < 0)
        return 0;
    say_wait();
    int added = next ? insert_songs(PLAYLIST_INSERT_FIRST, PLAYLIST_INSERT)
                     : insert_songs(PLAYLIST_INSERT_LAST,
                                    PLAYLIST_INSERT_LAST);
    if (added > 0)
        rb->playlist_set_modified(NULL, true);
    return added;
}

/* ---- starting ---- */

static enum play_result start(int index)
{
#ifdef HAVE_SHARED_CODEC_PLUGIN_BUFFER
    /* The decoder goes where this app is: leave word where to start */
    struct system_status *status = rb->global_status;

    if (rb->playlist_get_track_info(NULL, index, &info) < 0)
        return PLAY_FAILED;
    status->resume_index = index;
    status->resume_crc32 = rb->crc_32(info.filename,
                                      rb->strlen(info.filename), 0xffffffff);
    status->resume_elapsed = 0;
    status->resume_offset = 0;
    return PLAY_ON_LEAVING;
#else
    rb->playlist_start(index, 0, 0);
    return PLAY_STARTED;
#endif
}

enum play_result play_album_from(int row)
{
    if (!rb->warn_on_pl_erase())
        return PLAY_KEPT_PLAYLIST;
    if (!make_playlist())
        return PLAY_FAILED;
    int index = MIN(row, rb->playlist_amount() - 1);
    if (rb->global_settings->playlist_shuffle)
        index = rb->playlist_shuffle(*rb->current_tick, index);
    return start(index);
}

enum play_result play_album_shuffled(void)
{
    if (!rb->warn_on_pl_erase())
        return PLAY_KEPT_PLAYLIST;
    if (!make_playlist())
        return PLAY_FAILED;
    rb->playlist_shuffle(*rb->current_tick, -1);
    return start(0);
}

/* ---- now playing ---- */

const char *playing_path(void)
{
    const struct mp3entry *track = rb->audio_status() & AUDIO_STATUS_PLAY
                                   ? rb->audio_current_track() : NULL;
    int index = rb->global_status->resume_index;

    if (track && track->path[0])
        return track->path;
    if (index < 0 || rb->playlist_amount() == 0 ||
        rb->playlist_get_track_info(NULL, index, &info) < 0)
        return NULL;
    return info.filename;
}

static struct album_key key_of(const struct mp3entry *song)
{
    const char *artist = song->albumartist && song->albumartist[0]
                         ? song->albumartist : song->artist;

    return album_key(song->album, artist ? artist : "");
}

static bool is_same(struct album_key a, struct album_key b)
{
    return a.name == b.name && a.check == b.check;
}

bool is_playing(const struct album *album)
{
    const struct mp3entry *song = rb->audio_current_track();

    if (!(rb->audio_status() & AUDIO_STATUS_PLAY) || !song || !song->album)
        return false;
    return is_same(album->key, key_of(song)) ||
           is_same(album->key, album_key(song->album, various_artists_name));
}

int album_of(const char *path, void *memory)
{
    struct mp3entry *song = memory;

    if (!path || !rb->get_metadata(song, -1, path))
        return -1;
    if (!song->album || !song->album[0])
        return album_find(album_key(no_album_name, ""));
    int number = album_find(key_of(song));
    if (number < 0)
        number = album_find(album_key(song->album, various_artists_name));
    return number;
}
