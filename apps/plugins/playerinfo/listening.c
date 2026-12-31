/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "listening.h"
#include "lib/ui/ui_utf8.h"

#ifdef HAVE_TAGCACHE

enum phase { PHASE_ARTISTS, PHASE_ALBUMS, PHASE_TRACKS, PHASE_DONE };
static const int phase_tags[] = {
    [PHASE_ARTISTS] = tag_artist, [PHASE_ALBUMS] = tag_album,
    [PHASE_TRACKS] = tag_title,
};

static struct listening *result;
static struct tagcache_search search;
static bool searching;
static enum phase phase;
static uint64_t music_ms, played_ms;
static char text[TAGCACHE_BUFSZ];

enum listening_state listening_state(void)
{
    return rb->tagcache_get_stat()->ready ? LISTENING_READY
                                          : LISTENING_NOT_BUILT;
}

bool listening_plays_are_counted(void)
{
    return rb->global_settings->runtimedb;
}

void listening_start(struct listening *listening)
{
    result = listening;
    rb->memset(result, 0, sizeof(*result));
    phase = PHASE_ARTISTS;
    searching = false;
    music_ms = played_ms = 0;
}

void listening_stop(void)
{
    if (searching)
        rb->tagcache_search_finish(&search);
    searching = false;
}

/* `search` is on the track, and `text` is its title */
static void add_most_played(uint32_t plays)
{
    int place = result->most_played_count;
    struct played_track *tracks = result->most_played;

    while (place > 0 && tracks[place - 1].plays < plays)
        place--;
    if (place == MOST_PLAYED_COUNT)
        return;
    if (result->most_played_count < MOST_PLAYED_COUNT)
        result->most_played_count++;
    rb->memmove(&tracks[place + 1], &tracks[place],
                (result->most_played_count - place - 1) * sizeof(tracks[0]));

    struct played_track *track = &tracks[place];
    track->plays = plays;
    ui_utf8_copy(track->title, text, sizeof(track->title));
    if (!rb->tagcache_retrieve(&search, search.idx_id, tag_artist, text,
                               sizeof(text)))
        text[0] = '\0';
    ui_utf8_copy(track->artist, text, sizeof(track->artist));
}

static void count_track(void)
{
    long plays = rb->tagcache_get_numeric(&search, tag_playcount);
    long length = rb->tagcache_get_numeric(&search, tag_length);
    long played = rb->tagcache_get_numeric(&search, tag_playtime);

    result->tracks++;
    music_ms += MAX(length, 0);
    played_ms += MAX(played, 0);
    result->music_seconds = music_ms / 1000;
    result->played_seconds = played_ms / 1000;
    if (plays <= 0)
        return;
    result->tracks_played++;
    result->plays += plays;
    add_most_played(plays);
}

static void count_entry(void)
{
    switch (phase) {
    case PHASE_ARTISTS:
        result->artists++;
        break;
    case PHASE_ALBUMS:
        result->albums++;
        break;
    default:
        rb->strlcpy(text, search.result, sizeof(text));
        count_track();
        break;
    }
}

bool listening_step(void)
{
    if (phase == PHASE_DONE)
        return false;
    if (!searching) {
        searching = rb->tagcache_search(&search, phase_tags[phase]);
        if (!searching)
            phase = PHASE_DONE;         /* it is being rebuilt, say */
        return searching;
    }
    if (rb->tagcache_get_next(&search, text, sizeof(text)))
        count_entry();
    else {
        listening_stop();
        phase++;
    }
    return true;
}

int listening_progress(void)
{
    int total = rb->tagcache_get_stat()->total_entries;

    if (phase == PHASE_DONE)
        return 1000;
    /* the names take a moment, the tracks nearly all of the time */
    return total > 0 ? MIN((uint64_t)result->tracks * 1000 / total, 1000) : 0;
}

#else /* !HAVE_TAGCACHE */

enum listening_state listening_state(void)
{
    return LISTENING_NO_DATABASE;
}

bool listening_plays_are_counted(void)
{
    return false;
}

void listening_start(struct listening *listening)
{
    rb->memset(listening, 0, sizeof(*listening));
}

bool listening_step(void) { return false; }
void listening_stop(void) { }
int listening_progress(void) { return 1000; }

#endif
