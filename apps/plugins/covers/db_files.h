/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The database's files, read straight through. The core's search functions
 * give one song or one name at a time and find an artist's albums by going
 * through all songs; the list of all albums needs one pass over them. */
#ifndef COVERS_DB_FILES_H
#define COVERS_DB_FILES_H

#include "plugin.h"

/* Enough for any text in the database */
#define DB_TEXT_SIZE TAGCACHE_BUFSZ

enum db_state {
    DB_READY,
    DB_NONE,                    /* never built */
    DB_BUSY,                    /* being built or changed */
};
enum db_state db_state(void);
/* While it is being built: songs found so far */
int db_songs_found(void);

void db_init(void);
/* Open the files until db_close(). The database isn't changed meanwhile, and
 * another thread waits. false: there is none that can be read. */
bool db_open(void);
void db_close(void);

/* The rest is for between those two. */

/* Another value once the database was built again or added to */
uint32_t db_stamp(void);

int db_song_count(void);
/* Up to `count` songs from number `first` on; returns how many. A deleted
 * song's flag has FLAG_DELETED. */
int db_read_songs(struct index_entry *songs, int first, int count);
/* The text at tag_seek[tag] of a song */
bool db_read_text(int tag, int32_t seek, char *text, size_t size);

#endif
