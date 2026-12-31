/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The song that plays, or that played last. */
#ifndef LYRICS_SONG_H
#define LYRICS_SONG_H

#include "plugin.h"

struct song {
    char path[MAX_PATH];
    char title[80];                     /* the file's name if it has none */
    char artist[80];                    /* or "" */
    int32_t length;                     /* ms */
};
extern struct song song;

/* ---- song_info.c ---- */

/* Fill in `song` from a file's own data */
void song_describe(const char *path, const struct mp3entry *entry);
/* `song` as the playlist has it for when it goes on; `memory` is to work
 * with. false: there is none. */
bool song_find_last(void *memory, size_t size);
/* There is one to go on with. It may read the playlist. */
bool song_can_resume(void);

/* ---- song.c, where a song plays while this app is open (follows_music.h) ---- */

enum song_state { SONG_STOPPED, SONG_PAUSED, SONG_PLAYING };

/* Look at what plays. true: `song` is another one now, or more is known
 * about it. */
bool song_update(void);
enum song_state song_state(void);
/* As of the last song_update(), in ms, without the player's small jumps */
int32_t song_position(void);

void song_resume_last(void);
void song_pause(bool pause);
void song_seek(int32_t position);
void song_next(void);
/* To its start, or to the one before if that is where it is */
void song_previous(void);

#endif
