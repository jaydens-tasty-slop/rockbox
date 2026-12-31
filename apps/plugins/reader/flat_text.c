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
#include "flat_text.h"
#include "reader_string.h"
#include "lib/ui/ui_utf8.h"

static void flush(struct flat_writer *writer)
{
    if (writer->buffered
        && io_write(writer->file, writer->buffer, writer->buffered) != writer->buffered)
        writer->failed = true;
    writer->buffered = 0;
}

static void put(struct flat_writer *writer, char byte)
{
    if (writer->buffered == sizeof(writer->buffer))
        flush(writer);
    writer->buffer[writer->buffered++] = byte;
    writer->offset++;
}

static void open_paragraph(struct flat_writer *writer, int flags)
{
    if (writer->offset - writer->link_start > FLAT_LINK_LIMIT && !(flags & FLAT_CONTINUED))
        flat_link_end(writer);
    writer->paragraph_start = writer->offset;
    put(writer, FLAT_PARAGRAPH);
    put(writer, FLAT_ARGUMENT | writer->kind | flags);
    put(writer, FLAT_ARGUMENT | writer->depth);
    writer->after_break = false;
    writer->open = true;
    writer->space = false;
    writer->written_style = 0;
    writer->written_link = 0;
}

static void close_paragraph(struct flat_writer *writer)
{
    if (writer->open)
        put(writer, '\n');
    writer->open = writer->space = false;
}

void flat_start(struct flat_writer *writer, int file)
{
    memset(writer, 0, offsetof(struct flat_writer, buffer));
    writer->file = file;
}

void flat_paragraph(struct flat_writer *writer, enum flat_kind kind, int depth)
{
    close_paragraph(writer);
    writer->kind = kind;
    writer->depth = depth < 0 ? 0 : depth > 7 ? 7 : depth;
}

/* A paragraph past the limit is split at a space, or anywhere between two
 * characters once there has been none for a while. */
static bool split_if_long(struct flat_writer *writer, bool at_space, int flags)
{
    uint32_t length = writer->offset - writer->paragraph_start;
    if (!writer->open || length <= FLAT_PARAGRAPH_LIMIT
        || (!at_space && length <= FLAT_PARAGRAPH_LIMIT + 256))
        return false;
    close_paragraph(writer);
    open_paragraph(writer, FLAT_CONTINUED | flags);
    return true;
}

static void put_hash(struct flat_writer *writer, uint32_t hash)
{
    for (int i = 0; i < FLAT_HASH_SIZE; i++, hash >>= 6)
        put(writer, FLAT_ARGUMENT | (hash & 0x3f));
}

/* A link ends before the space that follows it. */
static void end_old_link(struct flat_writer *writer)
{
    if (!writer->written_link || writer->link_number == writer->written_link)
        return;
    put(writer, FLAT_LINK_END);
    writer->written_link = 0;
}

/* Before a character: what has changed since the last one. */
static void put_marks(struct flat_writer *writer)
{
    if (writer->style != writer->written_style)
    {
        put(writer, FLAT_STYLE);
        put(writer, FLAT_ARGUMENT | writer->style);
        writer->written_style = writer->style;
    }
    if (writer->link_number == writer->written_link)
        return;
    put(writer, FLAT_LINK);
    put_hash(writer, writer->link.path);
    put_hash(writer, writer->link.anchor);
    writer->written_link = writer->link_number;
}

static void put_character_byte(struct flat_writer *writer, char byte)
{
    if (!ui_utf8_is_inside(&byte))
        split_if_long(writer, writer->space, writer->after_break ? 0 : FLAT_CUT_LINE);
    if (!writer->open)
        open_paragraph(writer, 0);
    end_old_link(writer);
    if (writer->space && !writer->after_break)
        put(writer, ' ');
    writer->space = false;
    if (!ui_utf8_is_inside(&byte))
        put_marks(writer);
    put(writer, byte);
    writer->after_break = false;
}

static void put_preformatted(struct flat_writer *writer, char byte)
{
    if (byte == '\n')
        flat_break(writer);
    else if (byte == '\t')
        flat_text(writer, "    ", 4);
    else if ((unsigned char)byte >= 0x20)
        put_character_byte(writer, byte);
}

void flat_text(struct flat_writer *writer, const char *text, int size)
{
    for (int i = 0; i < size; i++)
    {
        unsigned char byte = text[i];
        if (writer->kind == FLAT_PREFORMATTED)
            put_preformatted(writer, byte);
        else if (byte > 0x20)
            put_character_byte(writer, byte);
        else if (writer->open)
            writer->space = true;
    }
}

void flat_break(struct flat_writer *writer)
{
    /* The split ends the line as well, unless that line had ended before. */
    bool was_after_break = writer->after_break;
    if (split_if_long(writer, true, 0) && !was_after_break)
        return;
    if (!writer->open)
    {
        if (writer->kind != FLAT_PREFORMATTED)
            return;
        open_paragraph(writer, 0);
    }
    put(writer, FLAT_BREAK);
    writer->after_break = true;
    writer->space = false;
}

void flat_link(struct flat_writer *writer, struct flat_link link)
{
    writer->link = link;
    if (!++writer->link_count)
        ++writer->link_count;
    writer->link_number = writer->link_count;
    writer->link_start = writer->offset;
}

void flat_link_end(struct flat_writer *writer)
{
    writer->link_number = 0;
}

void flat_rule(struct flat_writer *writer)
{
    int kind = writer->kind;
    close_paragraph(writer);
    writer->kind = FLAT_RULE;
    open_paragraph(writer, 0);
    close_paragraph(writer);
    writer->kind = kind;
}

enum unpack_result flat_finish(struct flat_writer *writer, bool complete)
{
    static const char notice[] = "[The text ends here: this part of the file is damaged or too large.]";

    if (!complete)
    {
        flat_paragraph(writer, FLAT_CENTERED, 0);
        flat_text(writer, notice, sizeof(notice) - 1);
    }
    close_paragraph(writer);
    flush(writer);
    if (writer->failed)
        return UNPACK_CARD_ERROR;
    return complete ? UNPACK_COMPLETE : UNPACK_CUT_SHORT;
}
