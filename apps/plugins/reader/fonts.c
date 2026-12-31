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
#include "lib/char_stand_in.h"
#include "fonts.h"
#include "xml.h"

#define WIDTH_UNKNOWN   0xff

struct family
{
    const char *name;
    const char *file;               /* between the size and .fnt */
    uint8_t sizes[FONTS_SIZES];
};

/* The settings keep the place in here: new ones go to the end. */
static const struct family families[] = {
    { NULL, NULL, { 0 } },
    [FONTS_LARGE] = { "Helvetica", "Adobe-Helvetica", { 10, 12, 14, 16, 18, 21, 27 } },
    [FONTS_HEAVY] = { "Nimbus", "Nimbus", { 10, 11, 12, 13, 14, 19 } },
    { "Terminus", "Terminus", { 12, 14, 16, 18, 20, 22, 24, 28 } },
    [FONTS_FIXED] = { "Fixed", "Fixed", { 8, 9, 10, 13, 18 } },
    { "Unifont", "GNU-Unifont", { 16 } },
    { "WenQuanYi", "WenQangYi-Song", { 9, 10, 11, 12 } },
    { "Mincho", "Sazanami-Mincho", { 9, 10, 11, 12, 13, 14 } },
    { "Century", "Adobe-Century", { 13, 15, 17, 19, 23, 28 } },
};

/* What was asked last: a page has few characters that a font might lack. */
#define KEPT_ANSWERS    16          /* a power of 2 */
#define IS_LACKING      0x80000000

struct loaded_font
{
    int id;                         /* below 0: not loaded */
    uint32_t missing_sign;          /* a checksum of what it draws for others */
    uint32_t answers[KEPT_ANSWERS]; /* the character, and IS_LACKING */
    struct font_widths *widths;     /* NULL: not kept */
};

static struct loaded_font regular = { .id = -1 };
static struct loaded_font bold = { .id = -1 };
static bool is_heavy;

static void forget_widths(struct loaded_font *font)
{
    struct font_widths *widths = font->widths;

    if (!widths)
        return;
    rb->memset(widths->of, WIDTH_UNKNOWN, sizeof(widths->of));
    rb->memset(widths->is_wide, 0, sizeof(widths->is_wide));
    widths->wide = WIDTH_UNKNOWN;
}

static void forget_answers(struct loaded_font *font)
{
    rb->memset(font->answers, 0, sizeof(font->answers));
}

void fonts_keep_widths(struct font_widths *two)
{
    regular.widths = two;
    bold.widths = two ? two + 1 : NULL;
    forget_widths(&regular);
    forget_widths(&bold);
}

int fonts_family_count(void)
{
    return ARRAYLEN(families);
}

const char *fonts_family_name(int family)
{
    return families[family].name;
}

static void font_path(char *path, size_t size, int family, int points, const char *weight)
{
    rb->snprintf(path, size, FONT_DIR "/%02d-%s%s.fnt", points, families[family].file, weight);
}

int fonts_family_sizes(int family, int sizes[FONTS_SIZES])
{
    char path[80];
    int count = 0;

    for (int i = 0; i < FONTS_SIZES && families[family].sizes[i]; i++)
    {
        font_path(path, sizeof(path), family, families[family].sizes[i], "");
        if (rb->file_exists(path))
            sizes[count++] = families[family].sizes[i];
    }
    return count;
}

static int nearest_size(int family, int wanted)
{
    int sizes[FONTS_SIZES];
    int count = fonts_family_sizes(family, sizes), nearest = 0;

    for (int i = 0; i < count; i++)
        if (!nearest || abs(sizes[i] - wanted) < abs(nearest - wanted))
            nearest = sizes[i];
    return nearest;
}

/* false: there is no file of the family; without a picture it is offered too. */
bool fonts_read_name(int family, int size, struct font_name *picture)
{
    char path[80];
    int points = nearest_size(family, size);

    if (!points)
        return false;
    font_path(path, sizeof(path), family, points, "");
    font_name_read(picture, path, families[family].name);
    return true;
}

static void load_font(struct loaded_font *font, const char *path)
{
    font->id = path ? rb->font_load(path) : -1;
    font->missing_sign = 0;
    forget_answers(font);
    forget_widths(font);
}

int fonts_load(int family, int size)
{
    char path[80];

    fonts_unload();
    int points = family == FONTS_PLAYER ? 0 : nearest_size(family, size);
    if (points)
    {
        font_path(path, sizeof(path), family, points, "");
        load_font(&regular, path);
        font_path(path, sizeof(path), family, points, "-Bold");
        load_font(&bold, rb->file_exists(path) ? path : NULL);
    }
    else
    {
        load_font(&regular, NULL);
        load_font(&bold, NULL);
    }
    is_heavy = points && family == FONTS_HEAVY;
    return regular.id < 0 ? 0 : points;
}

static void unload_font(struct loaded_font *font)
{
    if (font->id >= 0)
        rb->font_unload(font->id);
    font->id = -1;
}

void fonts_unload(void)
{
    unload_font(&regular);
    unload_font(&bold);
}

static struct loaded_font *font_for(int style)
{
    return style & FLAT_BOLD && bold.id >= 0 ? &bold : &regular;
}

int fonts_id(int style)
{
    int id = font_for(style)->id;
    return id < 0 ? FONT_UI : id;
}

bool fonts_lacks(int style)
{
    return style & FLAT_BOLD && bold.id < 0;
}

bool fonts_can_thicken(void)
{
    return !is_heavy;
}

int fonts_letter_gap(int style)
{
    return fonts_lacks(style)
        && (is_heavy || rb->font_get(fonts_id(style))->height < FONTS_SMALL);
}

/* ---- What a font lacks ------------------------------------------------------- */

static uint32_t glyph_checksum(int font, uint32_t character)
{
    struct font *metrics = rb->font_get(font);
    int width = rb->font_get_width(metrics, character);
    int size = metrics->depth ? (metrics->height * width + 1) / 2
                              : (metrics->height + 7) / 8 * width;
    const unsigned char *bits = rb->font_get_bits(rb->font_get(font), character);
    uint32_t checksum = 2166136261u ^ width;

    while (size--)
        checksum = (checksum ^ *bits++) * 16777619u;
    return checksum;
}

/* A font draws the same sign for all that it lacks: there is no other way to
 * ask it. */
static bool draws_missing_sign(struct loaded_font *font, int style, uint32_t character)
{
    int id = fonts_id(style);

    if (!font->missing_sign)
        font->missing_sign = glyph_checksum(id, rb->font_get(id)->defaultchar);
    return glyph_checksum(id, character) == font->missing_sign;
}

/* The player looks for its font for such letters only when it measures one. */
static void ask_for_other_font(uint32_t character, int style)
{
    char text[5];

    text[xml_put_utf8(text, character)] = '\0';
    rb->font_measurestring((const unsigned char *)text, sizeof(text), INT_MAX, NULL, NULL,
                           fonts_id(style));
}

static bool find_lacking(uint32_t character, int style)
{
    struct loaded_font *font = font_for(style);

    if (character > 0xffff && sizeof(ucschar_t) < sizeof(character))
        return true;
    if (!draws_missing_sign(font, style, character))
        return false;
    ask_for_other_font(character, style);
    return draws_missing_sign(font, style, character);
}

static bool is_lacking(uint32_t character, int style)
{
    uint32_t *answer = &font_for(style)->answers[character % KEPT_ANSWERS];

    if ((*answer & ~IS_LACKING) != character)
        *answer = character | (find_lacking(character, style) ? IS_LACKING : 0);
    return *answer & IS_LACKING;
}

static const char *stand_in(void *context, uint32_t character, int style)
{
    const char *text = char_stand_in(character);

    (void)context;
    return text && is_lacking(character, style) ? text : NULL;
}

/* ---- Widths ------------------------------------------------------------------- */

/* The Chinese "one". */
#define A_WIDE_LETTER 0x4e00

static int read_width(uint32_t character, int style)
{
    return io_is_mark(character) ? 0
         : rb->font_get_width(rb->font_get(fonts_id(style)), character);
}

static int wide_width(struct font_widths *widths, uint32_t character, int style)
{
    uint32_t bit = character - FONTS_WIDE_START;
    uint8_t *known = &widths->is_wide[bit / 8], mask = 1 << bit % 8;

    if (*known & mask)
        return widths->wide;
    if (widths->wide == WIDTH_UNKNOWN)
        widths->wide = read_width(A_WIDE_LETTER, style);
    int width = read_width(character, style);
    if (width == widths->wide)
        *known |= mask;
    return width;
}

static void check_widths(struct loaded_font *font, int style)
{
    if (font->widths && font->widths->wide != WIDTH_UNKNOWN
        && font->widths->wide != read_width(A_WIDE_LETTER, style))
        forget_widths(font);
}

void fonts_check_widths(void)
{
    check_widths(&regular, 0);
    check_widths(&bold, FLAT_BOLD);
    forget_answers(&regular);
    forget_answers(&bold);
}

static int plain_width(uint32_t character, int style)
{
    struct font_widths *widths = font_for(style)->widths;

    if (widths && character >= FONTS_WIDE_START && character < FONTS_WIDE_END)
        return wide_width(widths, character, style);
    if (!widths || character >= FONTS_KEPT_WIDTHS)
        return read_width(character, style);
    if (widths->of[character] == WIDTH_UNKNOWN)
        widths->of[character] = read_width(character, style);
    return widths->of[character];
}

static int spaced_width(uint32_t character, int style)
{
    int width = plain_width(character, style);

    return width ? width + fonts_letter_gap(style) : 0;
}

static int character_width(void *context, uint32_t character, int style)
{
    const char *text = character < 0x80 ? NULL : stand_in(context, character, style);
    int width = 0;

    if (!text)
        return spaced_width(character, style);
    while (*text)
    {
        ucschar_t letter;
        text = (const char *)rb->utf8decode((const unsigned char *)text, &letter);
        width += spaced_width(letter, style);
    }
    return width;
}

static int line_height(void *context, int style)
{
    (void)context;
    return rb->font_get(fonts_id(style))->height;
}

struct layout_font fonts_for_layout(void)
{
    return (struct layout_font){ character_width, line_height, stand_in, NULL };
}
