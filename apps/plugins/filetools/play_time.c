/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "play_time.h"
#include "playlist_file.h"
#include "song.h"
#include "lang.h"
#include "plugintexts/filetools.h"

static struct play_time *counting;      /* NULL: none runs */
static bool counts_file;
static struct playlist_file *const playlist = &shared_playlist;

/* In the current playlist. The display index goes from 1 to amount, in the
 * order they play; the index goes around the end. */
static struct { int index, display_index; } now, next;
static bool goes_back;

static char tag[MAX_PATH];              /* "": every song counts */

/* ---- the tag that Single Mode goes by ---- */

static const struct {
    int mode;
    ui_text_id name, only_this;
    size_t field;
} tags[] = {
    { SINGLE_MODE_ALBUM, LANG_ID3_ALBUM, FILES_THIS_ALBUM,
      offsetof(struct mp3entry, album) },
    { SINGLE_MODE_ALBUM_ARTIST, FILES_ALBUM_ARTIST, FILES_THIS_ALBUM_ARTIST,
      offsetof(struct mp3entry, albumartist) },
    { SINGLE_MODE_ARTIST, LANG_ID3_ARTIST, FILES_THIS_ARTIST,
      offsetof(struct mp3entry, artist) },
    { SINGLE_MODE_COMPOSER, LANG_ID3_COMPOSER, FILES_THIS_COMPOSER,
      offsetof(struct mp3entry, composer) },
    { SINGLE_MODE_GROUPING, FILES_GROUPING, FILES_THIS_GROUPING,
      offsetof(struct mp3entry, grouping) },
    { SINGLE_MODE_GENRE, LANG_ID3_GENRE, FILES_THIS_GENRE,
      offsetof(struct mp3entry, genre_string) },
};
static char tag_text[MAX_PATH];         /* of the song that plays */

/* -1: Single Mode is off */
static int tag_index(void)
{
    for (unsigned i = 0; i < ARRAYLEN(tags); i++)
        if (tags[i].mode == rb->global_settings->single_mode)
            return i;
    return -1;
}

static const char *tag_of(const struct mp3entry *entry)
{
    int index = tag_index();
    const char *text = NULL;

    if (index >= 0)
        text = *(char *const *)((const char *)entry + tags[index].field);
    return text ? text : "";
}

const char *play_time_tag_name(void)
{
    return *tag_text ? ui_tr(tags[tag_index()].name) : NULL;
}

ui_text_id play_time_only_this(void)
{
    return tags[tag_index()].only_this;
}

const char *play_time_tag_text(void)
{
    return tag_text;
}

/* ---- the song that plays ---- */

static void set_now(struct play_time *time, const struct mp3entry *entry,
                    uint32_t elapsed, uint32_t offset)
{
    time->has_now = true;
    time->now.length = entry->length;
    time->now.size = entry->filesize;
    time->now.elapsed = MIN(elapsed, entry->length);
    time->now.offset = MIN(offset, entry->filesize);
}

/* NULL: nothing plays */
static const struct mp3entry *playing(void)
{
    return rb->audio_status() & AUDIO_STATUS_PLAY ? rb->audio_current_track()
                                                  : NULL;
}

static void read_now(struct play_time *time)
{
    static struct playlist_track_info info;
    const struct mp3entry *track = playing();

    if (track)
        set_now(time, track, track->elapsed, track->offset);
    else if (rb->playlist_get_track_info(NULL, now.index, &info) == 0 &&
             song_read(info.filename)) {
        /* where the music goes on once it is started again */
        track = &song;
        set_now(time, track, rb->global_status->resume_elapsed,
                rb->global_status->resume_offset);
    } else
        time->failed++;
    rb->strlcpy(tag_text, track ? tag_of(track) : "", sizeof(tag_text));
}

/* Another song: one further on, whose amounts move with it, or not */
static bool move_on(struct play_time *time, const struct mp3entry *track)
{
    int index = rb->playlist_get_display_index();

    if (index != now.display_index + 1 || !time->complete ||
        time->after.songs == 0 || *tag)
        return false;
    time->before.songs++;
    time->before.milliseconds += time->now.length;
    time->before.bytes += time->now.size;
    time->after.songs--;
    time->after.milliseconds -= MIN(time->after.milliseconds, track->length);
    time->after.bytes -= MIN(time->after.bytes, track->filesize);
    now.display_index = index;
    return true;
}

bool play_time_follow(struct play_time *time)
{
    const struct mp3entry *track = playing();

    if (!track || !time->has_now)
        return true;
    if (rb->playlist_amount() != time->amount)
        return false;
    if (rb->playlist_get_display_index() != now.display_index &&
        !move_on(time, track))
        return false;
    set_now(time, track, track->elapsed, track->offset);
    return true;
}

/* ---- adding up ---- */

static void add_song(struct play_amount *amount)
{
    amount->songs++;
    amount->milliseconds += song.length;
    amount->bytes += song.filesize;
}

/* The playlist's songs after this one, or before it, are done */
static void finish_direction(void)
{
    if (goes_back) {
        counting->complete = true;
        return;
    }
    counting->after_complete = true;
    goes_back = true;
    next = now;
}

static bool take_next(void)
{
    int step = goes_back ? -1 : 1, amount = counting->amount;

    next.display_index += step;
    next.index = (next.index + step + amount) % amount;
    return next.display_index >= 1 && next.display_index <= amount;
}

static void current_step(void)
{
    static struct playlist_track_info info;

    if (!take_next()) {
        finish_direction();
        return;
    }
    if (rb->playlist_get_track_info(NULL, next.index, &info) < 0 ||
        !song_read(info.filename)) {
        counting->failed++;
        counting->looked_at++;
    } else if (*tag && rb->strcmp(tag, tag_of(&song)) != 0)
        finish_direction();
    else {
        add_song(goes_back ? &counting->before : &counting->after);
        counting->looked_at++;
    }
}

static void file_step(void)
{
    switch (playlist_file_next(playlist)) {
    case PLAYLIST_SONG:
        counting->amount++;
        counting->looked_at++;
        if (song_read(playlist->path))
            add_song(&counting->after);
        else
            counting->failed++;
        break;
    case PLAYLIST_DONE:
        counting->after_complete = counting->complete = true;
        break;
    default:
        break;
    }
}

bool play_time_step(void)
{
    if (!counting)
        return false;
    if (counts_file)
        file_step();
    else
        current_step();
    if (!counting->complete)
        return true;
    play_time_stop();
    return false;
}

void play_time_stop(void)
{
    if (counting && counts_file)
        playlist_file_close(playlist);
    counting = NULL;
}

bool play_time_is_running(void)
{
    return counting != NULL;
}

bool play_time_start_current(struct play_time *time, bool same_tag)
{
    play_time_stop();
    rb->memset(time, 0, sizeof(*time));
    time->amount = rb->playlist_amount();
    rb->playlist_get_resume_info(&now.index);
    now.display_index = rb->playlist_get_display_index();
    if (time->amount <= 0 || now.index < 0 || now.index >= time->amount)
        return false;

    read_now(time);
    rb->strlcpy(tag, same_tag ? tag_text : "", sizeof(tag));
    time->looked_at = 1;
    next = now;
    goes_back = counts_file = false;
    counting = time;
    return true;
}

bool play_time_start_file(struct play_time *time, const char *path)
{
    play_time_stop();
    rb->memset(time, 0, sizeof(*time));
    if (!playlist_file_open(playlist, path))
        return false;
    counts_file = true;
    counting = time;
    return true;
}

int play_time_progress(const struct play_time *time)
{
    if (time->complete)
        return 1000;
    if (counts_file)
        return playlist->size > 0
               ? (int64_t)playlist->position * 1000 / playlist->size : 0;
    return time->amount > 0 ? time->looked_at * 1000 / time->amount : 0;
}

/* ---- what it comes to ---- */

struct play_amount play_time_played(const struct play_time *time)
{
    return (struct play_amount){
        .songs = time->before.songs + (time->has_now ? 1 : 0),
        .milliseconds = time->before.milliseconds + time->now.elapsed,
        .bytes = time->before.bytes + time->now.offset,
    };
}

struct play_amount play_time_left(const struct play_time *time)
{
    return (struct play_amount){
        .songs = time->after.songs,
        .milliseconds = time->after.milliseconds + time->now.length -
                        time->now.elapsed,
        .bytes = time->after.bytes + time->now.size - time->now.offset,
    };
}

struct play_amount play_time_total(const struct play_time *time)
{
    struct play_amount played = play_time_played(time);
    struct play_amount left = play_time_left(time);

    return (struct play_amount){
        .songs = played.songs + left.songs,
        .milliseconds = played.milliseconds + left.milliseconds,
        .bytes = played.bytes + left.bytes,
    };
}
