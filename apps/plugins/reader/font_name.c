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
#include "font_name.h"
#include "reader_io.h"
#include "reader_string.h"

/* What a .fnt file begins with (firmware/font.c reads the same), in the byte
 * order of our players. The letters follow, then where each one starts among
 * them, then their widths. */
struct font_header
{
    char version[4];
    uint16_t max_width, height, ascent, depth;
    uint32_t first, missing, count;
    uint32_t bits_size, offsets, widths;
};

#define LONG_OFFSETS_FROM   0xffdb  /* bytes of letters */

struct font_file
{
    int file;
    struct font_header header;
    int offset_size;                /* 2 or 4 bytes */
    uint32_t offsets_at, widths_at;
};

struct glyph
{
    uint32_t at;
    int width;
};

static bool open_font(struct font_file *font, const char *path)
{
    struct font_header *header = &font->header;

    font->file = io_open(path);
    if (font->file < 0)
        return false;
    if (!io_read_at(font->file, 0, header, sizeof(*header))
        || memcmp(header->version, "RB12", 4) || header->depth
        || !header->height || header->height > FONT_NAME_HEIGHT)
        return false;
    font->offset_size = header->bits_size < LONG_OFFSETS_FROM ? 2 : 4;
    uint32_t end = sizeof(*header) + header->bits_size;
    font->offsets_at = (end + font->offset_size - 1) & -font->offset_size;
    font->widths_at = font->offsets_at + header->offsets * font->offset_size;
    return true;
}

static bool find_glyph(const struct font_file *font, unsigned char letter, struct glyph *glyph)
{
    const struct font_header *header = &font->header;
    uint32_t index = letter - header->first, offset = 0;
    uint8_t width = header->max_width;

    if (letter < header->first || index >= header->count)
        return false;
    if (header->offsets
        && !io_read_at(font->file, font->offsets_at + index * font->offset_size, &offset,
                       font->offset_size))
        return false;
    if (header->widths && !io_read_at(font->file, font->widths_at + index, &width, 1))
        return false;
    if (!header->offsets)
        offset = index * ((header->height + 7) / 8 * header->max_width);
    glyph->at = sizeof(*header) + offset;
    glyph->width = width;
    return true;
}

static bool measure(const struct font_file *font, const char *name, struct font_name *picture)
{
    int width = 0, rows = (font->header.height + 7) / 8;
    struct glyph glyph;

    for (; *name; name++)
    {
        if (!find_glyph(font, *name, &glyph))
            return false;
        width += glyph.width;
    }
    if (width * rows > FONT_NAME_SIZE)
        return false;
    picture->width = width;
    return true;
}

static bool copy_letters(const struct font_file *font, const char *name,
                         struct font_name *picture)
{
    int x = 0, rows = (font->header.height + 7) / 8;
    struct glyph glyph;

    for (; *name; name++)
    {
        if (!find_glyph(font, *name, &glyph))
            return false;
        for (int row = 0; row < rows; row++)
            if (!io_read_at(font->file, glyph.at + row * glyph.width,
                            picture->bits + row * picture->width + x, glyph.width))
                return false;
        x += glyph.width;
    }
    return true;
}

bool font_name_read(struct font_name *picture, const char *path, const char *name)
{
    struct font_file font;
    bool done = open_font(&font, path) && measure(&font, name, picture)
        && copy_letters(&font, name, picture);

    picture->height = done ? font.header.height : 0;
    if (font.file >= 0)
        io_close(font.file);
    return done;
}
