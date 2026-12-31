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
/* Breaks flat text into lines and pages, forward and backward, for any font.
 * It measures and never draws. A place in the text is a byte offset, so it
 * stays right when the font or the size changes. */
#ifndef READER_LAYOUT_H
#define READER_LAYOUT_H

#include "flat_text.h"

#define LAYOUT_MAX_LINES    48
/* A line of Arabic or Hebrew must fit in one: pieces would change places. */
#define LAYOUT_RUN_SIZE     256
#define LAYOUT_CACHE_SIZE   2048
#define LAYOUT_STAND_IN     5

/* Added to flat_style for the words of a heading. */
#define LAYOUT_HEADING      4
/* And for those of a link. */
#define LAYOUT_LINK         8

/* In a text shown as it is, the rest of a line that was too long is moved in
 * by this share of the page, which leaves room for a mark. */
#define LAYOUT_WRAP_DIVISOR 16

struct layout_font
{
    /* Width of a character, and height of a line, in enum flat_style plus
     * LAYOUT_HEADING. */
    int (*character_width)(void *context, uint32_t character, int style);
    int (*line_height)(void *context, int style);
    /* What to write for a character that the font lacks, at most
     * LAYOUT_STAND_IN bytes; NULL: the character itself. Its width is that of
     * the character. Optional. */
    const char *(*stand_in)(void *context, uint32_t character, int style);
    void *context;
};

struct layout_line
{
    uint32_t start;                 /* of its text */
    uint32_t end;                   /* without the space the line broke at */
    uint32_t next;                  /* start of the following line */
    int16_t x;
    int16_t y;
    int16_t width;
    int16_t height;
    int16_t stretch;                /* pixels to spread over its spaces */
    int16_t spaces;
    uint8_t style;                  /* at its start */
    uint8_t kind;                   /* enum flat_kind */
    bool ragged;                    /* is written from the right: not stretched */
    bool wrapped;                   /* goes on from the line above, in a text shown
                                     * as it is */
};

struct layout_page
{
    uint32_t start;
    uint32_t next;                  /* of the following page; the size at the end */
    int line_count;
    struct layout_line lines[LAYOUT_MAX_LINES];
};

struct layout
{
    int file;
    uint32_t size;
    int width;
    int height;
    int line_gap;                   /* extra pixels between lines */
    bool justify;
    struct layout_font font;
    uint32_t cache_start;
    int cache_size;
    uint8_t cache[LAYOUT_CACHE_SIZE];
};

/* Words that are drawn together. */
struct layout_run
{
    int x;
    int width;
    int style;
    bool is_right_to_left;          /* some of it */
    uint32_t start;                 /* of its text */
    char text[LAYOUT_RUN_SIZE];
};

/* Walks along a line. */
struct layout_cursor
{
    uint32_t offset;
    int x;
    int style;
    int spaces;
};

/* What layout_character() returns past the end. */
#define LAYOUT_END          -1

/* The caller sets width, height, line_gap, justify and font. */
bool layout_open(struct layout *layout, const char *flat_path);
void layout_close(struct layout *layout);
/* Reads the character at *offset, or a mark of flat_text.h, and moves on. The
 * mark's other bytes are the caller's to skip. */
int layout_character(struct layout *layout, uint32_t *offset);
int layout_mark_size(int character);    /* of those bytes; 0 for a character */
/* Is this one of the bytes after its first? */
bool layout_is_inside_character(struct layout *layout, uint32_t offset);
/* The link after the mark that ends at offset. */
struct flat_link layout_link(struct layout *layout, uint32_t offset);
/* Where the mark ends of the link that the text at offset is part of. */
uint32_t layout_link_before(struct layout *layout, uint32_t offset);
/* Is this one never drawn? The two that say whether Arabic letters join aren't
 * meant: the core leaves them out, after joining. */
bool layout_is_left_out(int character);
/* Hebrew, Arabic and the like. */
bool layout_is_right_to_left(int character);
/* Where the paragraph that holds offset starts. */
uint32_t layout_paragraph(struct layout *layout, uint32_t offset);
/* The page whose first line holds offset. */
void layout_forward(struct layout *layout, uint32_t offset, struct layout_page *page);
/* The page that ends just before offset. False at the start of the text. */
bool layout_backward(struct layout *layout, uint32_t offset, struct layout_page *page);

void layout_line_start(const struct layout_line *line, struct layout_cursor *cursor);
bool layout_next_run(struct layout *layout, const struct layout_line *line,
                     struct layout_cursor *cursor, struct layout_run *run);

#endif
