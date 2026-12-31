/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The songs in a playlist file, one at a time. The core can go through one
 * too, but not in steps with a screen of ours between them. */
#ifndef FILETOOLS_PLAYLIST_FILE_H
#define FILETOOLS_PLAYLIST_FILE_H

#include "paths.h"

struct playlist_file {
    int file;
    bool is_utf8, line_was_cut;
    int size, position;         /* bytes; how far it is */
    char folder[MAX_PATH];
    char path[MAX_PATH];        /* the song found */
    char title[MAX_PATH];       /* its #EXTINF text, or "" */
};

enum playlist_found {
    PLAYLIST_NOTHING,           /* a line was read; nothing to tell */
    PLAYLIST_SONG, PLAYLIST_DONE,
};

/* It is large, so whoever reads one uses this, one at a time */
extern struct playlist_file shared_playlist;

/* false: it can't be opened */
bool playlist_file_open(struct playlist_file *playlist, const char *path);
enum playlist_found playlist_file_next(struct playlist_file *playlist);
void playlist_file_close(struct playlist_file *playlist);

#endif
