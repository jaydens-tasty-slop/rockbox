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
/* The reader's own text format. Every source (a book's chapter, a plain text
 * file) is turned into it on the card once, and page layout knows only this.
 *
 * A paragraph is FLAT_PARAGRAPH, a kind byte, a depth byte, UTF-8 text, '\n'.
 * In the text, FLAT_STYLE and a style byte switch bold and italic, and
 * FLAT_BREAK starts a new line. FLAT_LINK and FLAT_LINK_SIZE bytes start a
 * link to a place in the book, which ends at FLAT_LINK_END, the next link or
 * the paragraph's end. No other control characters occur. */
#ifndef READER_FLAT_TEXT_H
#define READER_FLAT_TEXT_H

#include <stddef.h>
#include "reader_io.h"

#define FLAT_PARAGRAPH    0x02
#define FLAT_STYLE        0x03
#define FLAT_LINK         0x04
#define FLAT_LINK_END     0x05
#define FLAT_BREAK        0x0b
#define FLAT_HEADER_SIZE  3

/* The bytes after a mark have this bit, so none of them looks like '\n'. */
#define FLAT_ARGUMENT     0x40

/* Where a link goes, six bits in a byte. */
struct flat_link
{
    uint32_t path;                  /* text_hash() of the file's path in the book */
    uint32_t anchor;                /* and of the id there, 0 for its start */
};
/* The anchor of a link to a picture, which path is. */
#define FLAT_PICTURE      0xffffffff
#define FLAT_HASH_SIZE    6
#define FLAT_LINK_SIZE    (2 * FLAT_HASH_SIZE)
/* After this many bytes a link ends with its paragraph: some are never closed. */
#define FLAT_LINK_LIMIT   600

enum flat_kind
{
    FLAT_BODY, FLAT_HEADING, FLAT_SUBHEADING, FLAT_LIST_ITEM, FLAT_PREFORMATTED,
    FLAT_CENTERED, FLAT_RULE,
    FLAT_KIND_MASK = 15,
    FLAT_CONTINUED = 16,            /* the rest of a paragraph that was too long */
    FLAT_CUT_LINE = 32              /* and of one of its lines */
};

enum flat_style { FLAT_BOLD = 1, FLAT_ITALIC = 2 };

/* Layout goes back to the start of a paragraph, so they are kept short. */
#define FLAT_PARAGRAPH_LIMIT  4096

/* How turning a source into flat text went. */
enum unpack_result
{
    UNPACK_COMPLETE,
    UNPACK_CUT_SHORT,               /* the text says so where it ends */
    UNPACK_CARD_ERROR
};

struct flat_writer
{
    int file;
    uint32_t offset;                /* of the next byte */
    uint32_t paragraph_start;
    bool failed;
    bool open;                      /* inside a paragraph */
    bool after_break;               /* the last byte is one */
    bool space;                     /* a space is due before the next word */
    uint8_t kind;
    uint8_t depth;
    uint8_t style;                  /* wanted */
    uint8_t written_style;
    struct flat_link link;
    uint16_t link_number;           /* wanted; 0: the text is no link */
    uint16_t written_link;
    uint16_t link_count;
    uint32_t link_start;
    int buffered;
    char buffer[512];
};

void flat_start(struct flat_writer *writer, int file);
/* Ends the open paragraph. The next text starts one of this kind. */
void flat_paragraph(struct flat_writer *writer, enum flat_kind kind, int depth);
/* Collapses white space, except in FLAT_PREFORMATTED. */
void flat_text(struct flat_writer *writer, const char *text, int size);
void flat_break(struct flat_writer *writer);
/* The text up to flat_link_end() is a link. */
void flat_link(struct flat_writer *writer, struct flat_link link);
void flat_link_end(struct flat_writer *writer);
void flat_rule(struct flat_writer *writer);
/* complete: whether the source could be read to its end. */
enum unpack_result flat_finish(struct flat_writer *writer, bool complete);

#endif
