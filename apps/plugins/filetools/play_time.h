/* SPDX-License-Identifier: GPL-2.0-or-later */
/* How long a playlist is, how much of it has been played and how much is
 * left: added up song by song, the ones that come next first. */
#ifndef FILETOOLS_PLAY_TIME_H
#define FILETOOLS_PLAY_TIME_H

#include "plugin.h"
#include "lib/ui/ui_texts.h"

struct play_amount {
    int songs;
    uint64_t milliseconds, bytes;
};

struct play_time {
    struct play_amount before, after;   /* the song that plays */
    /* The song that plays. A playlist file has none: length is 0. */
    struct { uint32_t length, elapsed, size, offset; } now;
    bool has_now;
    int failed;                         /* songs that couldn't be read */
    int amount, looked_at;              /* songs in all, and so far */
    bool after_complete;                /* what is left is known... */
    bool complete;                      /* ...and everything is */
};

/* The current playlist. `same_tag`: only the songs around this one that share
 * the tag that Single Mode goes by. false: there is no playlist. */
bool play_time_start_current(struct play_time *time, bool same_tag);
/* A playlist file; `amount` is not known then. false: it can't be opened */
bool play_time_start_file(struct play_time *time, const char *path);
/* false: finished */
bool play_time_step(void);
void play_time_stop(void);
bool play_time_is_running(void);
/* 0..1000 */
int play_time_progress(const struct play_time *time);

/* Bring the song that plays up to date. false: it is another one that can't
 * be followed, so start again. */
bool play_time_follow(struct play_time *time);

/* The tag that Single Mode goes by: "Album", and its text; NULL if Single
 * Mode is off or the song has no such tag. After play_time_start_current(). */
const char *play_time_tag_name(void);
const char *play_time_tag_text(void);
/* "This album", for the tag that has a name */
ui_text_id play_time_only_this(void);

struct play_amount play_time_total(const struct play_time *time);
struct play_amount play_time_played(const struct play_time *time);
struct play_amount play_time_left(const struct play_time *time);

#endif
