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
/* The links on a page: notes, and other places in the book. */
#ifndef READER_LINKS_H
#define READER_LINKS_H

#include "layout.h"

/* Finds the page's links one after another. *at is where to look on: 0 at first,
 * and then where the text of the link that was found starts. */
bool links_next(struct layout *layout, const struct layout_page *page, uint32_t *at);
/* The link whose text is nearest to this point of the page, up to reach pixels
 * away. *at becomes where its text starts. run is only memory to work in. */
bool links_find(struct layout *layout, const struct layout_page *page, int x, int y,
                int reach, struct layout_run *run, uint32_t *at);
struct flat_link links_target(struct layout *layout, uint32_t at);
/* The text of the link. */
void links_text(struct layout *layout, uint32_t at, char *text, int size);
/* Is it one that a note has, such as "[12]" or "*"? */
bool links_is_note(const char *text);

#endif
