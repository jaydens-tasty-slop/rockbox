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
#include "encoding.h"
#include "reader_screens.h"

enum { ROW_FONT, ROW_SIZE, ROW_SPACING, ROW_EDGES, ROW_LAYOUT, ROW_ENCODING, ROW_COUNT };

/* The rows that make a difference for this file. */
static uint8_t rows[ROW_COUNT];
enum { ID_ROWS = 1 };

static const ui_text_id spacings[SPACING_COUNT] = { READER_TIGHT, READER_NORMAL, READER_WIDE };
static const ui_text_id layouts[LINES_COUNT] = { READER_AUTOMATIC, READER_JOINED, READER_AS_IT_IS };
/* In the order of encoding.c */
static const ui_text_id encodings[ENCODING_COUNT] = {
    READER_AUTOMATIC, READER_DOS, READER_WESTERN, READER_CENTRAL, READER_CENTRAL_ISO,
    READER_CYRILLIC, READER_GREEK, READER_TURKISH, READER_HEBREW, READER_ARABIC, READER_THAI,
    READER_JAPANESE, READER_CHINESE_SIMPLIFIED, READER_CHINESE_TRADITIONAL, READER_KOREAN };
static int loaded_size;             /* 0: the player's font */

static void row_draw(struct rect r, int index, bool focused)
{
    static const ui_text_id labels[ROW_COUNT] = {
        READER_FONT, READER_SIZE, READER_LINES, READER_STRAIGHT_EDGES, READER_LAYOUT,
        READER_ENCODING };
    int family = page_font_choice()->family;
    struct text_options options = book_text_options();
    char size[8];
    const char *values[ROW_COUNT] = {
        family == FONTS_PLAYER ? ui_tr(READER_PLAYERS_FONT) : fonts_family_name(family), size,
        ui_tr(spacings[reader_settings.spacing]),
        ui_tr(reader_settings.justify ? LANG_ON : LANG_OFF),
        ui_tr(layouts[options.lines]), ui_tr(encodings[options.encoding]) };

    (void)focused;
    if (loaded_size)
        rb->snprintf(size, sizeof(size), "%d", loaded_size);
    else
        rb->strlcpy(size, "-", sizeof(size));
    ui_list_row(r, UI_ICON_NONE, ui_tr(labels[rows[index]]), values[rows[index]]);
}

static struct ui_list list = {
    .draw_row = row_draw, .first_id = ID_ROWS };

static void draw_sample(struct rect area)
{
    static const char *const sample[] = { "It was a bright day,", "and the lamp was lit." };
    struct layout_font font = fonts_for_layout();
    int step = font.line_height(font.context, 0);

    ui_card(area, 0);
    area = rect_inset(area, ui_metrics.margin, ui_metrics.gap);
    struct rect previous = ui_clip(area);
    ui_text_run(area.x, area.y, sample[0], fonts_id(0), false, ui_colors.text);
    ui_text_run(area.x, area.y + step, sample[1], fonts_id(0), false, ui_colors.text);
    ui_clip_restore(previous);
}

static void text_draw(void)
{
    struct rect area = ui_screen_area();
    struct layout_font font = fonts_for_layout();

    ui_header(&area, ui_tr(READER_TEXT), false);
    ui_key_hint_if_room(&area, ui_tr(UI_CHANGE));
    int sample_height = 2 * font.line_height(font.context, 0) + 2 * ui_metrics.gap;
    if (area.h - sample_height > 2 * ui_metrics.row)
    {
        draw_sample(rect_cut_bottom(&area, sample_height));
        rect_cut_bottom(&area, ui_metrics.gap);
    }
    ui_list(area, &list);
}

static void use_font(int family, int size)
{
    loaded_size = fonts_load(family, size);
    page_font_choice()->family = loaded_size ? family : FONTS_PLAYER;
    if (loaded_size)
        page_font_choice()->size = loaded_size;
}

static void choose_size(void)
{
    static char labels[FONTS_SIZES][4];
    const char *names[FONTS_SIZES];
    int sizes[FONTS_SIZES], selected = 0;
    int count = fonts_family_sizes(page_font_choice()->family, sizes);

    if (!loaded_size || !count)
    {
        ui_toast(ui_tr(READER_FONT_FIRST));
        return;
    }
    for (int i = 0; i < count; i++)
    {
        rb->snprintf(labels[i], sizeof(labels[i]), "%d", sizes[i]);
        names[i] = labels[i];
        if (sizes[i] == loaded_size)
            selected = i;
    }
    int chosen = ui_choose(ui_tr(READER_SIZE), names, count, selected);
    if (chosen >= 0)
        use_font(page_font_choice()->family, sizes[chosen]);
}

/* The page reads the file again. */
static void use_options(struct text_options options)
{
    book_set_text_options(options);
    if (book_state() == BOOK_OPENING)
        ui_pop();
}

static void choose_layout(void)
{
    struct text_options options = book_text_options();
    const char *names[LINES_COUNT];

    ui_tr_all(names, layouts, LINES_COUNT);
    int chosen = ui_choose(ui_tr(READER_LAYOUT), names, LINES_COUNT, options.lines);

    if (chosen >= 0)
    {
        options.lines = chosen;
        use_options(options);
    }
}

static void choose_encoding(void)
{
    struct text_options options = book_text_options();
    const char *names[ENCODING_COUNT];

    ui_tr_all(names, encodings, ENCODING_COUNT);
    int chosen = ui_choose(ui_tr(READER_ENCODING), names, ENCODING_COUNT, options.encoding);
    if (chosen >= 0)
    {
        options.encoding = chosen;
        use_options(options);
    }
}

static void find_rows(void)
{
    list.count = 0;
    for (int row = 0; row < ROW_COUNT; row++)
    {
        bool is_for_paragraphs = row == ROW_SPACING || row == ROW_EDGES;
        bool is_for_files = row == ROW_LAYOUT || row == ROW_ENCODING;
        if ((is_for_paragraphs && book_is_as_it_is()) || (is_for_files && !book_is_plain_text()))
            continue;
        rows[list.count++] = row;
    }
}

static void text_enter(void)
{
    find_rows();
    use_font(page_font_choice()->family, page_font_choice()->size);
}

static bool text_event(const struct ui_event *event)
{
    if (event->type != UI_ACTIVATE)
        return ui_list_event(&list, event);
    switch (rows[event->target - ID_ROWS])
    {
    case ROW_FONT:
        ui_push(&font_screen);
        break;
    case ROW_SIZE:
        choose_size();
        break;
    case ROW_SPACING:
        reader_settings.spacing = (reader_settings.spacing + 1) % SPACING_COUNT;
        break;
    case ROW_EDGES:
        reader_settings.justify = !reader_settings.justify;
        break;
    case ROW_LAYOUT:
        choose_layout();
        break;
    case ROW_ENCODING:
        choose_encoding();
        break;
    }
    reader_settings_save();
    return true;
}

const struct ui_screen text_screen = {
    .name = "text", .enter = text_enter, .draw = text_draw, .event = text_event,
};
