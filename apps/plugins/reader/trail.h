/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 The Rockbox YP3 port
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
/* The links that the reader followed, to go back to where they were. While a
 * note shows, the reader's place is still the one in the text. */
#ifndef READER_TRAIL_H
#define READER_TRAIL_H

#include <stdbool.h>
#include <stdint.h>

/* A place: a chapter and an offset in its text. */
struct book_place
{
    uint32_t chapter;
    uint32_t offset;
};

void trail_clear(void);
/* A link was followed from this place. */
void trail_follow(struct book_place from, bool is_note);
/* A page was turned, forward (1) or back (-1). Whoever reads on for long isn't
 * looking something up any more: that clears the trail. */
void trail_turn_page(int direction);
/* What shows now is read, even if it is a note. */
void trail_read_here(void);

/* The number of links to go back. */
int trail_length(void);
/* Where the link was, the oldest one being 0. */
struct book_place trail_place(int index);
/* Forgets the links from this one on. */
void trail_cut(int index);
/* Does the page still show that the last link led to? */
bool trail_is_at_link(void);
/* True while the reader looks at a note, with the place in the text. */
bool trail_is_in_note(struct book_place *text);

#endif
