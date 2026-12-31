/* SPDX-License-Identifier: GPL-2.0-or-later */
/* All albums, in a file on the card: what they are, their order by artist,
 * album and year, and where each letter begins. Memory holds only what shows,
 * so there may be any number of them (up to 65,535). */
#ifndef COVERS_ALBUM_LIST_H
#define COVERS_ALBUM_LIST_H

#include "plugin.h"

enum album_order { BY_ARTIST, BY_ALBUM, BY_YEAR, ORDER_COUNT };

#define ALBUM_TITLE_SIZE  80
#define ALBUM_ARTIST_SIZE 56

/* What tells an album from another, on the card and between sessions */
struct album_key { uint32_t name, check; };

struct album {
    struct album_key key;
    int32_t first_song, last_song;  /* the database's numbers; between them
                                     * may be songs of other albums */
    int32_t album_seek;         /* tag_seek of its songs */
    int32_t artist_seek;        /* or one of the two below */
    uint16_t song_count;
    uint16_t year;              /* 0: not known */
    char title[ALBUM_TITLE_SIZE];
    char artist[ALBUM_ARTIST_SIZE];
};

/* artist_seek: songs by several artists in one folder; songs with no album
 * in their tags, by anyone */
enum { VARIOUS_ARTISTS = -2, ANY_ARTIST = -1 };

struct album_key album_key(const char *title, const char *artist);
/* The names in the list of the songs of several artists, and of those with
 * no album */
extern const char various_artists_name[], no_album_name[];

/* A place where the list begins with another letter or year */
#define MARK_LABEL_SIZE 8
#define OTHER_MARK      "Other" /* for the letters that the font lacks */
struct album_mark {
    char label[MARK_LABEL_SIZE];
    uint16_t position;
};
#define MAX_MARKS 96

/* ---- making it: in the picture maker's thread ---- */

/* Is the file there, and made from the database as it is now? */
bool album_list_is_current(void);
/* Make it, in `memory`. false: no database, the card is full, or
 * `keep_going` said no. */
bool album_list_build(void *memory, size_t size, bool (*keep_going)(void));
/* Of building: 0 to 1000, and what it is at */
int album_list_progress(void);
int album_list_albums_found(void);

/* ---- reading it ---- */

void album_list_init(void);
bool album_list_open(void);
void album_list_close(void);
int album_count(void);

/* The album's number at a place in an order. Numbers stay the same in every
 * order, until the list is made again. */
int album_number_at(enum album_order order, int position);
int album_position_of(enum album_order order, int number);
/* false: the card can't be read, and the album is empty */
bool album_read(int number, struct album *album);
/* -1: it isn't there */
int album_find(struct album_key key);

int album_mark_count(enum album_order order);
const struct album_mark *album_marks(enum album_order order);
/* The mark that a position belongs to */
int album_mark_at(enum album_order order, int position);

#endif
