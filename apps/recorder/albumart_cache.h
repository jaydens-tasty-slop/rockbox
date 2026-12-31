/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/

/* Album art for players too small to keep a cover in RAM: each cover is
 * decoded once, at the size the skin asks for, into a file on the card, and
 * drawn from there row by row. */

#ifndef _ALBUMART_CACHE_H_
#define _ALBUMART_CACHE_H_

#include <stdbool.h>
#include "bmp.h"

struct screen;

/* A cached cover, open for drawing */
struct albumart_cover {
    int fd;
    short width, height;    /* at most the size asked for */
    bool bottom_up;         /* the last row comes first in the file */
};

/* UI thread: whether the playing track has a cover, at most DIM in size. A
 * new track is looked up in the background; until its answer the last
 * track's stands, and an answer that changes the picture asks for a full
 * update of the skins. */
bool albumart_cache_found(const struct dim *dim);

/* UI thread: open that cover; false while it is still being decoded */
bool albumart_cache_open(const struct dim *dim, struct albumart_cover *cover);

/* Draw the cover with its top left corner at X, Y, and close it */
void albumart_cache_draw(struct screen *display, struct albumart_cover *cover,
                         int x, int y);

#ifdef HAVE_LCD_PHOTO
/* UI thread: send the drawn cover to the panel in full colour, where it isn't
 * yet */
void albumart_cache_send_photo(void);
#ifdef HAVE_DEVLOG
/* Any thread, for screenshots: put what the panel shows of the cover in row Y
 * of the screen into ROW, a whole one */
void albumart_cache_photo_row(int y, fb_data *row);
#endif
#endif

/* The database thread does the background work: look up the track that
 * plays, and look again what had to wait */
void albumart_cache_lookup(void);
void albumart_cache_idle(void);
#ifdef ALBUMART_CACHE_PACED
/* A lookup over Bluetooth is on this thread */
bool albumart_cache_paced(void);
/* Between two steps of its search for a picture: let the sound fill its
 * buffer; false if the search has to stop */
bool albumart_cache_step(void);
#endif

enum albumart_result {
    ALBUMART_FOUND,         /* it is there already */
    ALBUMART_MADE,
    ALBUMART_NONE,          /* the track has no picture */
    ALBUMART_FAILED,        /* nor one that can be read */
    ALBUMART_NO_MEMORY,     /* at the moment */
    ALBUMART_CARD_FULL,
    ALBUMART_STOPPED,       /* by albumart_cache_stop() */
};

/* For a plugin: put the covers of TRACK, a path, on the card in all sizes that
 * the loaded skins ask for. Takes seconds. FOUND also if no skin shows
 * covers. */
enum albumart_result albumart_cache_make(const char *track);

/* About how many of ALBUMS have no cover on the card yet for the skins loaded, at
 * least ADDED; 0 if no cover would be made: no skin shows one, or the card is
 * nearly full */
int albumart_cache_missing(int albums, int added);

/* The decoders poll this */
bool albumart_cache_cancelled(void);

/* Stops a decode and waits until it has. True if there was one. */
bool albumart_cache_stop(void);

/* Before taking heap that a decode may hold: stops it and waits until it has
 * let go. It starts over by itself later. True if there was one. */
bool albumart_cache_release(void);

#ifdef ALBUMART_CACHE_OWN_MEMORY
/* The playback buffer takes all of the heap: before that, take the decoder's
 * memory, or give it back when others get the heap */
void albumart_cache_reserve(bool reserve);
#endif

#endif /* _ALBUMART_CACHE_H_ */
