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
#include "links.h"
#include "reader_string.h"
#include "xml.h"

#define LONGEST_NUMBER   6          /* "[123]" */

/* Does the page start with text of a link that began before it? The link may
 * have ended there, with its mark still to come. */
static bool starts_in_link(struct layout *layout, const struct layout_page *page)
{
    uint32_t next = page->lines[0].start;
    int character = layout_character(layout, &next);

    if (character == FLAT_STYLE)
    {
        next += layout_mark_size(character);
        character = layout_character(layout, &next);
    }
    return page->lines[0].style & LAYOUT_LINK && character != FLAT_LINK
        && character != FLAT_LINK_END;
}

bool links_next(struct layout *layout, const struct layout_page *page, uint32_t *at)
{
    if (!page->line_count)
        return false;
    if (!*at && starts_in_link(layout, page))
    {
        *at = layout_link_before(layout, page->lines[0].start) + FLAT_LINK_SIZE;
        return true;
    }
    uint32_t next = *at ? *at : page->start;
    while (next < page->next)
    {
        int character = layout_character(layout, &next);
        if (character == LAYOUT_END)
            break;
        next += layout_mark_size(character);
        if (character != FLAT_LINK)
            continue;
        *at = next;
        return true;
    }
    return false;
}

/* From a number to the range that starts at start. */
static int distance(int number, int start, int size)
{
    if (number < start)
        return start - number;
    return number < start + size ? 0 : number - start - size + 1;
}

bool links_find(struct layout *layout, const struct layout_page *page, int x, int y,
                int reach, struct layout_run *run, uint32_t *at)
{
    struct layout_cursor cursor;
    int nearest = reach + 1;

    for (int i = 0; i < page->line_count; i++)
    {
        const struct layout_line *line = &page->lines[i];
        int below = distance(y, line->y, line->height);
        if (below >= nearest)
            continue;
        layout_line_start(line, &cursor);
        while (layout_next_run(layout, line, &cursor, run))
        {
            int away = below + distance(x, run->x, run->width);
            if (!(run->style & LAYOUT_LINK) || away >= nearest)
                continue;
            nearest = away;
            *at = layout_link_before(layout, run->start) + FLAT_LINK_SIZE;
        }
    }
    return nearest <= reach;
}

struct flat_link links_target(struct layout *layout, uint32_t at)
{
    return layout_link(layout, at - FLAT_LINK_SIZE);
}

void links_text(struct layout *layout, uint32_t at, char *text, int size)
{
    int length = 0;

    while (length + 4 < size)
    {
        int character = layout_character(layout, &at);
        if (character == LAYOUT_END || character == '\n' || character == FLAT_LINK
            || character == FLAT_LINK_END)
            break;
        at += layout_mark_size(character);
        if (character == FLAT_BREAK)
            character = ' ';
        if (character >= ' ' && !layout_is_left_out(character))
            length += xml_put_utf8(text + length, character);
    }
    text[length] = '\0';
}

bool links_is_note(const char *text)
{
    bool is_short = strlen(text) <= LONGEST_NUMBER;
    return is_short && (text[0] == '[' || text[0] == '(' || text[0] == '*'
                        || (text[0] >= '0' && text[0] <= '9'));
}
