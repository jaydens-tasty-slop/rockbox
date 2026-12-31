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

/* Rows are read from the card while drawing; this keeps the ones in view, in
 * book_rows_memory(). */
#define KEPT_LINES     16
#define ID_ROWS        1
#define MAX_INDENT     3

static struct kept_line
{
    int index;                      /* -1: empty */
    struct epub_contents line;
} *kept;

_Static_assert(KEPT_LINES * sizeof(*kept) <= BOOK_ROWS_SIZE, "BOOK_ROWS_SIZE");

static const char *indented_line(int index, int *depth)
{
    int slot = index % KEPT_LINES;
    if (kept[slot].index != index)
    {
        kept[slot].index = book_contents_line(index, &kept[slot].line) ? index : -1;
        kept[slot].line.title[EPUB_CONTENTS_SIZE - 1] = '\0';
    }
    *depth = MIN(kept[slot].line.depth, MAX_INDENT);
    return kept[slot].index < 0 ? "" : kept[slot].line.title;
}

static struct ui_list list;
static int here;                    /* the line of the page */

static void row_draw(struct rect r, int index, bool focused)
{
    int depth;
    const char *title = indented_line(index, &depth);

    (void)focused;
    rect_cut_left(&r, depth * ui_metrics.margin);
    if (index == here)
        ui_spoken(r, "Bookmark");
    ui_list_row(r, index == here ? UI_ICON_BOOKMARK : UI_ICON_NONE, title, NULL);
}

static struct ui_list list = { .draw_row = row_draw, .first_id = ID_ROWS };

static void contents_enter(void)
{
    kept = book_rows_memory();
    for (int i = 0; i < KEPT_LINES; i++)
        kept[i].index = -1;
    list.count = book_contents_count();
    here = book_contents_here();
    ui_list_show(&list, here);
    ui_set_focus(ID_ROWS + here);
}

static void contents_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(READER_CONTENTS), false);
    ui_key_hint_if_room(&area, ui_tr(UI_OPEN));
    ui_list(area, &list);
}

static bool contents_event(const struct ui_event *event)
{
    if (event->type != UI_ACTIVATE)
        return ui_list_event(&list, event);
    book_go_to_contents(event->target - ID_ROWS);
    ui_pop();
    return true;
}

const struct ui_screen contents_screen = {
    .name = "contents", .enter = contents_enter, .draw = contents_draw,
    .event = contents_event,
};
