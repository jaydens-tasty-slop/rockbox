/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "finder.h"
#include "paths.h"
#include "playlist_file.h"

static enum { SOURCE_NONE, SOURCE_CARD, SOURCE_PLAYLIST } source;
static struct playlist_file *const playlist = &shared_playlist;
static struct text_query query;
static enum search_filter filter;
static bool shows_hidden;
static bool cut_short;
static int seen;

/* ---- what counts ---- */

static bool filter_takes(enum file_kind kind)
{
    static const enum file_kind kinds[FILTER_COUNT] = {
        [FILTER_MUSIC] = KIND_MUSIC, [FILTER_PLAYLISTS] = KIND_PLAYLIST,
        [FILTER_PICTURES] = KIND_PICTURE, [FILTER_TEXT] = KIND_TEXT,
    };

    return filter == FILTER_ALL || kinds[filter] == kind;
}

/* false: the card is full */
static bool found(const char *path, enum file_kind kind)
{
    cut_short = !results_add(path, kind);
    return !cut_short;
}

/* ---- on the card ---- */

static bool look_at_file(void)
{
    const char *name = shared_walk.name;

    seen++;
    if (!shared_walk.path_fits || (name[0] == '.' && !shows_hidden) ||
        !query_matches(&query, name))
        return true;

    enum file_kind kind = kind_of_file(name);
    return !filter_takes(kind) || found(shared_walk.path, kind);
}

static bool look_at_folder(void)
{
    const char *name = shared_walk.name;

    seen++;
    if (name[0] == '.' && !shows_hidden) {
        walk_stop(&shared_walk);        /* past everything in it */
        return true;
    }
    return !filter_takes(KIND_FOLDER) || !query_matches(&query, name) ||
           found(shared_walk.path, KIND_FOLDER);
}

static bool card_step(void)
{
    switch (walk_next(&shared_walk)) {
    case WALK_FILE:
        return look_at_file();
    case WALK_ENTER:
        return look_at_folder();
    case WALK_DONE:
        return false;
    default:
        return true;
    }
}

/* ---- in a playlist ---- */

static bool playlist_step(void)
{
    switch (playlist_file_next(playlist)) {
    case PLAYLIST_SONG:
        seen++;
        return !(query_matches(&query, playlist->path) ||
                 query_matches(&query, playlist->title)) ||
               found(playlist->path, kind_of_file(playlist->path));
    case PLAYLIST_DONE:
        return false;
    default:
        return true;
    }
}

/* ---- */

static bool open_source(const struct search *search)
{
    bool is_open;

    if (search->in_playlist) {
        source = SOURCE_PLAYLIST;
        is_open = playlist_file_open(playlist, search->place);
    } else {
        source = SOURCE_CARD;
        is_open = walk_start(&shared_walk, search->place);
    }
    if (!is_open)
        source = SOURCE_NONE;
    return is_open;
}

static void close_source(void)
{
    if (source == SOURCE_CARD)
        walk_stop(&shared_walk);
    else if (source == SOURCE_PLAYLIST)
        playlist_file_close(playlist);
    source = SOURCE_NONE;
}

enum finder_start_result finder_start(const struct search *search)
{
    finder_stop();
    filter = search->filter;
    /* the files that Files shows, or all in a hidden folder */
    shows_hidden = rb->global_settings->dirfilter == SHOW_ALL ||
                   rb->strstr(search->place, "/.");
    seen = 0;
    cut_short = false;
    if (!query_set(&query, search->typed))
        return FINDER_NO_WORDS;
    if (!open_source(search))
        return FINDER_NO_PLACE;
    if (!results_new(search)) {
        close_source();
        return FINDER_CARD_FULL;
    }
    return FINDER_STARTED;
}

bool finder_step(void)
{
    if (source == SOURCE_NONE)
        return false;
    if (source == SOURCE_CARD ? card_step() : playlist_step())
        return true;
    close_source();
    results_end(!cut_short);
    return false;
}

void finder_stop(void)
{
    if (source == SOURCE_NONE)
        return;
    close_source();
    results_end(false);
}

bool finder_is_running(void)
{
    return source != SOURCE_NONE;
}

int finder_seen(void)
{
    return seen;
}

const char *finder_place(void)
{
    return source == SOURCE_PLAYLIST ? playlist->path : shared_walk.path;
}

bool finder_was_cut_short(void)
{
    return cut_short;
}

int finder_not_seen(void)
{
    return shared_walk.unreadable + shared_walk.too_long;
}
