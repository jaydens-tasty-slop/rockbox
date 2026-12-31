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
#include "plain_text.h"
#include "encoding.h"
#include "reader_string.h"

#define TAB_WIDTH      8
/* This much of a file tells whether its lines are wrapped. */
#define SAMPLE_SIZE    0x10000

bool path_has_ending(const char *path, const char *ending)
{
    int length = strlen(path), size = strlen(ending);
    return length > size && !strcasecmp(path + length - size, ending);
}

static bool is_drawing(const char *path)
{
    return path_has_ending(path, ".nfo");
}

bool plain_text_is_as_it_is(const char *path, struct text_options options)
{
    return options.lines == LINES_AS_IT_IS
        || (options.lines == LINES_AUTOMATIC && is_drawing(path));
}

/* ---- As it is ----------------------------------------------------------------- */

struct exact_text
{
    struct flat_writer *writer;
    int column;
    bool after_return;
};

static bool is_first_byte(char byte)
{
    return (byte & 0xc0) != 0x80;
}

static void convert_byte(struct exact_text *exact, char byte)
{
    bool ends_return = exact->after_return && byte == '\n';

    exact->after_return = byte == '\r';
    if (ends_return)
        return;
    if (byte == '\t')
    {
        int spaces = TAB_WIDTH - exact->column % TAB_WIDTH;
        flat_text(exact->writer, "        ", spaces);
        exact->column += spaces;
    }
    else if (byte == '\n' || byte == '\r')
    {
        flat_break(exact->writer);
        exact->column = 0;
    }
    else
    {
        flat_text(exact->writer, &byte, 1);
        exact->column += is_first_byte(byte);
    }
}

static void convert_exactly(void *exact, const char *text, int size)
{
    for (int i = 0; i < size; i++)
        convert_byte(exact, text[i]);
}

/* ---- Reading the file ------------------------------------------------------------ */

struct source
{
    int file;
    uint32_t total;
    uint32_t done;
    int kept;                       /* bytes at the buffer's start from the last read */
    int size;                       /* bytes in the buffer; below 0: the card failed */
    int encoding;
    int other_encoding;             /* if it is automatic, and the file isn't UTF-8 */
    bool is_settled;
    struct text_cleaner cleaner;
};

static bool read_more(struct source *source, struct plain_text_work *work)
{
    int got = io_read(source->file, work->buffer + source->kept,
                      sizeof(work->buffer) - source->kept);

    source->done += got > 0 ? got : 0;
    source->size = got < 0 ? got : source->kept + got;
    source->kept = 0;
    return got > 0;
}

/* The first letters that aren't English tell whether the file is UTF-8. The
 * rest of one that began in the last read may come before them. */
static void settle_encoding(struct source *source, const uint8_t *data)
{
    int start = 0, first;

    if (source->encoding != ENCODING_AUTOMATIC || source->is_settled)
        return;
    while (start < 3 && start < source->size && !is_first_byte(data[start]))
        start++;
    for (first = start; first < source->size && data[first] < 0x80; first++)
        continue;
    if (first + 3 >= source->size && source->done < source->total)
        return;
    source->is_settled = true;
    if (!clean_is_utf8(data + start, source->size - start))
        source->encoding = source->other_encoding;
}

/* Decodes what is in the buffer. Half a character stays for the next read. */
static void decode(struct source *source, struct plain_text_work *work, bool is_last)
{
    struct text_cleaner *cleaner = &source->cleaner;
    int at = 0;

    while (at < source->size)
    {
        int size = source->size - at;
        int length = encoding_decode(source->encoding, work->buffer + at, &size, is_last,
                                     work->decoded, sizeof(work->decoded));
        if (!size)
            break;
        cleaner->send(cleaner->context, work->decoded, length);
        at += size;
    }
    source->kept = source->size - at;
    memmove(work->buffer, work->buffer + at, source->kept);
}

static int byte_order_mark_size(const uint8_t *data, int size)
{
    return size >= 3 && !memcmp(data, "\xef\xbb\xbf", 3) ? 3 : 0;
}

/* Sends the text of the file's first `limit` bytes. False if the card failed or
 * the reader stopped it. */
static bool read_text(struct source *source, uint32_t limit, clean_text_function send,
                      void *context, struct plain_text_work *work)
{
    io_seek(source->file, 0);
    source->done = source->kept = 0;
    clean_start(&source->cleaner, send, context);

    bool more = read_more(source, work);
    int start = more ? byte_order_mark_size(work->buffer, source->size) : 0;
    source->is_settled |= start > 0;
    while (more && !work->writer.failed && io_go_on(source->done, source->total))
    {
        settle_encoding(source, work->buffer);
        if (source->encoding == ENCODING_AUTOMATIC)
            clean_feed(&source->cleaner, (const char *)work->buffer + start, source->size - start);
        else
            decode(source, work, false);
        start = 0;
        if (source->done >= limit)
            return true;
        more = read_more(source, work);
    }
    if (more || source->size < 0)
        return false;
    if (source->encoding != ENCODING_AUTOMATIC)
        decode(source, work, true);
    clean_finish(&source->cleaner);
    return true;
}

/* ---- The whole file ----------------------------------------------------------------- */

static int find_margin(struct source *source, struct plain_text_work *work)
{
    struct line_joiner measuring = { .statistics = &work->statistics };

    memset(&work->statistics, 0, sizeof(work->statistics));
    return read_text(source, SAMPLE_SIZE, lines_text, &measuring, work)
         ? lines_margin(&work->statistics) : 0;
}

static bool convert_lines(struct source *source, enum text_lines lines,
                          struct plain_text_work *work)
{
    struct line_joiner joiner = {
        .writer = &work->writer, .joins_all = lines == LINES_JOINED,
        .margin = lines == LINES_AUTOMATIC ? find_margin(source, work) : 0 };
    bool complete = read_text(source, UINT32_MAX, lines_text, &joiner, work);

    lines_finish(&joiner);
    return complete;
}

static bool convert_as_it_is(struct source *source, struct plain_text_work *work)
{
    struct exact_text exact = { .writer = &work->writer };

    flat_paragraph(&work->writer, FLAT_PREFORMATTED, 0);
    return read_text(source, UINT32_MAX, convert_exactly, &exact, work);
}

enum unpack_result plain_text_unpack(const char *path, struct text_options options,
                                     const char *flat_path, struct plain_text_work *work)
{
    enum unpack_result result = UNPACK_CARD_ERROR;
    int from = io_open(path);
    int to = from < 0 ? -1 : io_create(flat_path);

    if (to >= 0)
    {
        struct source source = {
            .file = from, .total = io_size(from), .encoding = options.encoding,
            .other_encoding = is_drawing(path) ? ENCODING_DOS
                                               : encoding_of_codepage(options.codepage) };
        flat_start(&work->writer, to);
        bool complete = plain_text_is_as_it_is(path, options)
                      ? convert_as_it_is(&source, work)
                      : convert_lines(&source, options.lines, work);
        result = flat_finish(&work->writer, complete);
        io_close(to);
    }
    if (from >= 0)
        io_close(from);
    return result;
}
