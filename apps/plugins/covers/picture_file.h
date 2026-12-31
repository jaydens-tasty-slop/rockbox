/* SPDX-License-Identifier: GPL-2.0-or-later */
/* All small pictures made so far, in one file on the card. In front is a
 * table that says where an album's picture is; the pictures follow in the
 * order they were made.
 *
 * The power may go at any moment. So a picture is written whole and the file
 * closed before the table gets its entry, and every entry and picture has a
 * checksum: what was cut short is as if it had never been made. */
#ifndef COVERS_PICTURE_FILE_H
#define COVERS_PICTURE_FILE_H

#include "album_list.h"
#include "block_picture.h"

enum picture_state {
    PICTURE_UNKNOWN,            /* not made yet */
    PICTURE_MADE,
    PICTURE_MISSING,            /* the album has none, or none that Rockbox
                                 * can show */
};

/* Open it, or begin a new one with room for more than `albums`. false: the
 * card is full or can't be written; the app works without. */
bool picture_file_open(int albums);
/* Until picture_file_resume(), or for good: no file stays open */
void picture_file_close(void);
/* The card has no room left for more */
bool picture_file_is_full(void);

/* `stamp`: that of picture_source.h; may be NULL */
enum picture_state picture_file_state(struct album_key key, uint32_t *stamp);
/* false: it isn't there, or damaged */
bool picture_file_read(struct album_key key, int side, struct block *blocks);

/* ---- making one: for one thread at a time ---- */

bool picture_file_begin(void);
/* A row of the large picture, `side` pixels, upwards or downwards */
void picture_file_row(int y, const rgb565 *pixels);
/* After all rows: enter it under this key */
bool picture_file_finish(struct album_key key, uint32_t stamp);
/* Or instead: there is none */
bool picture_file_mark_missing(struct album_key key, uint32_t stamp);

#endif
