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
#include "plugin.h"
#include "reader_screens.h"

/* The links are read once, into book_rows_memory(). */
#define MAX_LINKS      200         /* an index has many on a page */
#define ID_ROWS        1

static struct found_link
{
    uint32_t at;
    char text[60];
} *found;

_Static_assert(MAX_LINKS * sizeof(*found) <= BOOK_ROWS_SIZE, "BOOK_ROWS_SIZE");

static void row_draw(struct rect r, int index, bool focused)
{
    (void)focused;
    ui_list_row(r, UI_ICON_NONE, found[index].text, NULL);
}

static struct ui_list list = { .draw_row = row_draw, .first_id = ID_ROWS };

static void links_enter(void)
{
    uint32_t at = 0;

    found = book_rows_memory();
    list.count = 0;
    while (list.count < MAX_LINKS && book_next_link(&at))
    {
        struct found_link *link = &found[list.count++];
        link->at = at;
        book_link_text(at, link->text, sizeof(link->text));
    }
    ui_list_show(&list, 0);
    ui_set_focus(ID_ROWS);
}

static void links_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(READER_LINKS), false);
    ui_key_hint_if_room(&area, ui_tr(UI_OPEN));
    ui_list(area, &list);
}

static bool links_event(const struct ui_event *event)
{
    if (event->type != UI_ACTIVATE)
        return ui_list_event(&list, event);
    uint32_t at = found[event->target - ID_ROWS].at;
    ui_pop();
    page_follow_link(at);
    return true;
}

const struct ui_screen links_screen = {
    .name = "links", .enter = links_enter, .draw = links_draw, .event = links_event,
};
