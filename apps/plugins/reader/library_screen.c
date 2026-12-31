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

enum { ID_ROWS = 1 };

/* RECENT_BOOKS of them and room for one more, in book_rows_memory(): no book is open here. */
static struct recent_book *books;

_Static_assert((RECENT_BOOKS + 1) * sizeof(*books) <= BOOK_ROWS_SIZE, "BOOK_ROWS_SIZE");

static void row_draw(struct rect r, int index, bool focused)
{
    char percent[8];
    (void)focused;
    rb->snprintf(percent, sizeof(percent), "%d%%", (int)books[index].progress / 10);
    ui_list_row(r, UI_ICON_BOOKMARK, books[index].title, percent);
}

static struct ui_list list = { .draw_row = row_draw, .first_id = ID_ROWS };

static void library_enter(void)
{
    /* Back from a book: keep its place. */
    if (!page_save())
        ui_toast(ui_tr(READER_PLACE_NOT_SAVED));
    book_close();
    ui_keep_awake(0);
    books = book_rows_memory();
    list.count = 0;
    int count = recent_count();
    for (int i = 0; i < count; i++)
        if (recent_get(i, &books[list.count]))
            list.count++;
}

static void library_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(READER_NAME), true);
    if (!list.count)
    {
        ui_message(area, UI_ICON_BOOKMARK, ui_tr(READER_NO_BOOKS),
                   ui_tr(READER_NO_BOOKS_HOW));
        return;
    }
    ui_key_hint_if_room(&area, ui_tr(READER_READ));
    ui_list(area, &list);
}

static void open_menu(void)
{
    const struct ui_app_menu menu = {
        .title = ui_tr(READER_NAME), .help = ui_tr(READER_LIBRARY_HELP) };
    ui_app_menu(&menu);
}

static bool library_event(const struct ui_event *event)
{
    int index = event->target - ID_ROWS;

    if (event->type == UI_KEY_MENU)
    {
        open_menu();
        return true;
    }
    if (event->type == UI_ACTIVATE_LONG)
    {
        if (ui_confirm(ui_tr(READER_TAKE_OFF_ASK)))
        {
            bool removed = recent_remove(books[index].path, &books[RECENT_BOOKS]);
            library_enter();
            if (!removed)
                ui_toast(ui_tr(READER_NOT_SAVED));
        }
        return true;
    }
    if (event->type != UI_ACTIVATE)
        return ui_list_event(&list, event);
    if (!rb->file_exists(books[index].path))
    {
        ui_toast(ui_tr(READER_FILE_GONE));
        return true;
    }
    book_open(books[index].path);
    ui_push(&page_screen);
    return true;
}

const struct ui_screen library_screen = {
    .name = "library", .enter = library_enter, .draw = library_draw, .event = library_event,
};
