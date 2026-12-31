/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The app's second thread: it makes the album list, and then small pictures,
 * while the first one shows screens and answers keys. */
#ifndef COVERS_MAKER_H
#define COVERS_MAKER_H

#include "album_list.h"

enum maker_state {
    MAKER_LISTING,              /* the album list is being made */
    MAKER_LIST_FAILED,
    MAKER_AT_WORK,              /* the list is open; pictures follow */
    MAKER_DONE,                 /* every album has been looked at */
    MAKER_CARD_FULL,
};

/* `work`: WORK_BYTES for the decoder. false: no thread to be had. */
bool maker_start(void *work, size_t work_size);
/* Give up at once what it is at, and end the thread. No file is open after
 * that. Does nothing if it doesn't run. */
void maker_stop(void);
enum maker_state maker_state(void);

/* The albums on the screen, the most important first: they come before all
 * others. One with a picture is checked for a newer one, once a session. */
#define MAX_WISHES 16
void maker_wish(const int *numbers, int count);
/* Leave the processor to the screen while something moves */
void maker_pause(bool pause);

/* Counts up whenever an album's picture was made or found missing;
 * maker_last() is that album. */
unsigned maker_changes(void);
int maker_last(void);
/* Of all albums, how many have been looked at so far */
int maker_albums_seen(void);

/* Look at all albums now. Where Rockbox keeps Now Playing's covers on the card
 * it makes those too, for the theme in use. */
void maker_make_all(void);
/* It gave that up: Rockbox has too little memory for a cover */
bool maker_lacks_memory(void);

#endif
