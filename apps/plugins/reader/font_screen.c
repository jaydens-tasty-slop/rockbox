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
#include "font_name.h"
#include "reader_screens.h"

#define MAX_FAMILIES    10
#define ID_ROWS         1

/* The names' pictures are made once, into book_rows_memory(). */
static struct offered_font
{
    int family;
    struct font_name name;
} *offered;

_Static_assert(MAX_FAMILIES * sizeof(*offered) <= BOOK_ROWS_SIZE, "BOOK_ROWS_SIZE");

static struct ui_list list;

static void draw_name(struct rect r, const struct font_name *name)
{
    unsigned char covered[LCD_WIDTH];
    int width = MIN(name->width, r.w), top = r.y + (r.h - name->height) / 2;
    int left = ui_aligned(r, width, UI_LEFT);

    for (int y = 0; y < name->height; y++)
    {
        for (int x = 0; x < width; x++)
            covered[x] = font_name_pixel(name, x, y) ? 255 : 0;
        ui_cover_row(left, top + y, covered, width, ui_colors.text);
    }
}

static void row_draw(struct rect r, int index, bool focused)
{
    const struct offered_font *font = &offered[index];
    struct rect mark = rect_cut_right(&r, ui_metrics.icon);

    (void)focused;
    if (font->family == page_font_choice()->family)
        ui_icon(rect_centered(mark, ui_metrics.icon, ui_metrics.icon), UI_ICON_CHECK,
                ui_colors.accent);
    ui_spoken_state(mark, font->family == page_font_choice()->family);
    if (font->family == FONTS_PLAYER)
    {
        ui_text(r, ui_tr(READER_PLAYERS_FONT), ui_colors.text, UI_LEFT);
        return;
    }
    ui_spoken(r, fonts_family_name(font->family));
    if (ui_visible(r))
        draw_name(r, &font->name);
}

static struct ui_list list = { .draw_row = row_draw, .first_id = ID_ROWS };

/* Only families with a file on the card are offered. */
static void fonts_enter(void)
{
    int selected = 0;

    offered = book_rows_memory();
    list.count = 0;
    for (int family = 0; family < MIN(fonts_family_count(), MAX_FAMILIES); family++)
    {
        struct offered_font *font = &offered[list.count];
        font->name.height = 0;
        if (family != FONTS_PLAYER
            && !fonts_read_name(family, ui_metrics.text, &font->name))
            continue;
        if (family == page_font_choice()->family)
            selected = list.count;
        font->family = family;
        list.count++;
    }
    ui_list_show(&list, selected);
    ui_set_focus(ID_ROWS + selected);
}

static void fonts_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(READER_FONT), false);
    ui_key_hint(&area, ui_tr(READER_CHOOSE), NULL);
    ui_list(area, &list);
}

static bool fonts_event(const struct ui_event *event)
{
    if (event->type != UI_ACTIVATE)
        return ui_list_event(&list, event);
    page_font_choice()->family = offered[event->target - ID_ROWS].family;
    if (!page_font_choice()->size)
        page_font_choice()->size = ui_metrics.text;
    ui_pop();                       /* the text screen loads it */
    return true;
}

const struct ui_screen font_screen = {
    .name = "fonts", .enter = fonts_enter, .draw = fonts_draw, .event = fonts_event,
};
