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
#include "trail.h"

#define LONGEST_TRAIL   8
#define LONGEST_LOOK    32          /* pages, before the way back is forgotten */
#define LONGEST_NOTE    3           /* pages: after more of them it isn't a note */

static struct
{
    struct followed
    {
        struct book_place place;
        int pages;                  /* turned since, not counting later links */
        bool is_note;
    } links[LONGEST_TRAIL];
    int length;
} trail;

void trail_clear(void)
{
    trail.length = 0;
}

void trail_follow(struct book_place from, bool is_note)
{
    /* The older ones are worth more than the last. */
    if (trail.length == LONGEST_TRAIL)
        trail.length--;
    trail.links[trail.length++] = (struct followed){ from, 0, is_note };
}

void trail_turn_page(int direction)
{
    if (!trail.length)
        return;
    struct followed *last = &trail.links[trail.length - 1];
    last->pages += direction;
    if (last->pages > LONGEST_NOTE)
        last->is_note = false;
    if (last->pages > LONGEST_LOOK)
        trail_clear();
}

void trail_read_here(void)
{
    for (int i = 0; i < trail.length; i++)
        trail.links[i].is_note = false;
}

int trail_length(void)
{
    return trail.length;
}

struct book_place trail_place(int index)
{
    return trail.links[index].place;
}

void trail_cut(int index)
{
    trail.length = index;
}

bool trail_is_at_link(void)
{
    return trail.length && !trail.links[trail.length - 1].pages;
}

bool trail_is_in_note(struct book_place *text)
{
    int first = trail.length;

    /* A note may lead to another note. */
    while (first && trail.links[first - 1].is_note)
        first--;
    if (first == trail.length)
        return false;
    *text = trail.links[first].place;
    return true;
}
