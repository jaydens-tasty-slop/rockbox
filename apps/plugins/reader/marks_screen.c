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
#include "marks.h"
#include "reader_screens.h"

/* The first row adds or removes one here; the others are the bookmarks. */
enum { ID_HERE = 1, ID_MARKS };

static void row_draw(struct rect r, int index, bool focused)
{
    char percent[8];

    (void)focused;
    if (!index)
    {
        bool marked = marks_on_page() >= 0;
        ui_list_row(r, marked ? UI_ICON_TRASH : UI_ICON_PLUS,
                    ui_tr(marked ? READER_UNMARK_PAGE : READER_MARK_PAGE), NULL);
        return;
    }
    const struct mark *mark = marks_get(index - 1);
    rb->snprintf(percent, sizeof(percent), "%d%%", (int)mark->progress / 10);
    ui_list_row(r, UI_ICON_BOOKMARK, mark->text, percent);
}

static struct ui_list list = { .draw_row = row_draw, .first_id = ID_HERE };

static void marks_enter(void)
{
    list.count = 1 + marks_count();
}

static void marks_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(READER_BOOKMARKS), false);
    ui_key_hint_if_room(&area, ui_tr(READER_CHOOSE));
    ui_list(area, &list);
}

static void show_result(enum marks_result result, ui_text_id done)
{
    static const ui_text_id problems[] = {
        [MARKS_FULL] = READER_REMOVE_MARK_FIRST, [MARKS_NOT_SAVED] = READER_NOT_SAVED };

    ui_toast(ui_tr(result == MARKS_OK ? done : problems[result]));
    marks_enter();
    ui_redraw();
}

static bool marks_event(const struct ui_event *event)
{
    int index = event->target - ID_MARKS;

    if (event->type == UI_ACTIVATE_LONG && index >= 0)
    {
        if (ui_confirm(ui_tr(READER_REMOVE_MARK_ASK)))
            show_result(marks_remove(index), READER_REMOVED);
        return true;
    }
    if (event->type != UI_ACTIVATE)
        return ui_list_event(&list, event);
    if (index >= 0)
    {
        book_go_to_place(marks_get(index)->place);
        ui_pop();
    }
    else if (marks_on_page() >= 0)
        show_result(marks_remove(marks_on_page()), READER_REMOVED);
    else
        show_result(marks_add(), READER_ADDED);
    return true;
}

const struct ui_screen marks_screen = {
    .name = "bookmarks", .enter = marks_enter, .draw = marks_draw, .event = marks_event,
};
