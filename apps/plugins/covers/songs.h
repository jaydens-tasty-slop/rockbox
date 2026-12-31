/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The songs of the album that is open, in the order of their discs and
 * tracks. */
#ifndef COVERS_SONGS_H
#define COVERS_SONGS_H

#include "album_list.h"

#define SONG_TITLE_SIZE 72

struct song {
    char title[SONG_TITLE_SIZE];
    int track;                  /* 0: not known */
    int seconds;
};

/* The list goes into `memory`. More songs than fit there are left out. */
void songs_begin(const struct album *album, void *memory, size_t size);
/* Read some more; false: all are there */
bool songs_read_more(void);
int song_count(void);

/* Read what the rows show, one song at a time. true: there is something new
 * to draw. */
bool songs_load(int first_row, int row_count);
/* NULL: not read yet */
const struct song *song_at(int row);
/* The song's file, until the next call; NULL: the database was changed */
const char *song_path(int row);
/* The row of the song with this file, or -1 */
int song_find(const char *path);

#endif
