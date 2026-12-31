/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <string.h>
#include "line_builder.h"
#include "parse.h"
#include "stamps.h"

#define MAX_OFFSET (10 * 60 * 1000)

static int leading_spaces(const char *text, int length)
{
    int count = 0;

    while (count < length && text[count] == ' ')
        count++;
    return count;
}

/* ---- .lrc ---- */

bool parse_first_stamp(const char *line, int length, int *start,
                       struct stamp *stamp)
{
    *start = leading_spaces(line, length);
    return stamp_read(line + *start, length - *start, '[', stamp);
}

/* [name:value]: the value's place and length; -1: another line */
static int tag_value(const char *line, int length, const char *name,
                     int *value_length)
{
    int start = 0, end;

    while (name[start]) {
        if (start >= length || line[start] != name[start])
            return -1;
        start++;
    }
    for (end = start; end < length && line[end] != ']'; end++);
    if (end == length)
        return -1;
    *value_length = end - start;
    return start;
}

bool parse_is_offset_tag(const char *line, int length)
{
    int value_length;

    return tag_value(line, length, "[offset:", &value_length) >= 0;
}

static int read_offset(const char *text, int length)
{
    int position = leading_spaces(text, length), value = 0;
    bool is_negative = position < length && text[position] == '-';

    if (position < length && (text[position] == '-' ||
                              text[position] == '+'))
        position++;
    for (; position < length && digits_read(text + position, 1) >= 0 &&
           value < MAX_OFFSET; position++)
        value = value * 10 + digits_read(text + position, 1);
    if (value > MAX_OFFSET)
        value = 0;                      /* nobody means that */
    return is_negative ? -value : value;
}

static uint16_t keep_tag_text(struct lyrics *lyrics,
                              const struct text_reader *reader,
                              const char *text, int length)
{
    int room;
    char *kept = lyrics_text_room(lyrics, &room);

    if (!kept)
        return NO_TEXT;
    return lyrics_keep_text(lyrics, text_reader_decode(reader, text, length,
                                                       kept, room));
}

static void parse_tag(struct lyrics *lyrics, const struct text_reader *reader)
{
    const char *line = reader->line;
    int length, start;

    if ((start = tag_value(line, reader->length, "[ti:", &length)) >= 0)
        lyrics->title = keep_tag_text(lyrics, reader, line + start, length);
    else if ((start = tag_value(line, reader->length, "[ar:", &length)) >= 0)
        lyrics->artist = keep_tag_text(lyrics, reader, line + start, length);
    else if ((start = tag_value(line, reader->length, "[offset:",
                                &length)) >= 0)
        lyrics->offset = read_offset(line + start, length);
}

/* Where the next stamp within the text is, or its end */
static int find_word_stamp(const char *text, int length, struct stamp *stamp)
{
    int position = 0;

    while (position < length &&
           !stamp_read_any(text + position, length - position, stamp))
        position++;
    return position;
}

/* The text after a line's stamps, which may have more within it */
static void parse_words(const char *text,
                        int length, int32_t line_time)
{
    struct stamp stamp;
    int position = find_word_stamp(text, length, &stamp);

    builder_add(text, position);
    while (position < length) {
        builder_add_word(stamp.time - line_time);
        text += position + stamp.length;
        length -= position + stamp.length;
        position = find_word_stamp(text, length, &stamp);
        builder_add(text, position);
    }
}

/* false: there is no room for more */
static bool parse_lrc_line(struct lyrics *lyrics,
                           const struct text_reader *reader, int *stamps)
{
    struct stamp stamp;
    int position, count = 0;
    int32_t first_time = 0;

    if (!parse_first_stamp(reader->line, reader->length, &position, &stamp)) {
        parse_tag(lyrics, reader);
        return !lyrics->is_full;
    }
    do {
        if (!lyrics_add_line(lyrics, stamp.time, *stamps)) {
            lyrics_drop_lines(lyrics, count);
            return false;
        }
        if (count++ == 0)
            first_time = stamp.time;
        ++*stamps;
        position += stamp.length;
    } while (*stamps < NO_STAMP &&
             stamp_read(reader->line + position, reader->length - position,
                        '[', &stamp));

    builder_start(lyrics, reader);
    parse_words(reader->line + position, reader->length - position,
                first_time);
    return builder_finish(count) && *stamps < NO_STAMP;
}

static void parse_lrc(struct lyrics *lyrics, struct text_reader *reader)
{
    int stamps = 0;

    while (text_reader_next(reader))
        if (!reader->is_continued &&
            !parse_lrc_line(lyrics, reader, &stamps))
            break;
}

/* ---- .snc ---- */

int32_t parse_snc_stamp(const char *line, int length)
{
    static const uint8_t field_ends[] = { 2, 4, 6, 8 };
    static const int32_t field_units[] = { 3600000, 60000, 1000, 10 };
    int32_t time = 0;

    if (length < SNC_STAMP_LENGTH || memcmp(line, "\xA2\xE2", 2) ||
        memcmp(line + SNC_DIGITS_AT + SNC_DIGITS, "\xA2\xD0", 2))
        return -1;
    for (int i = 0; i < 4; i++) {
        int value = digits_read(line + field_ends[i], 2);
        if (value < 0)
            return -1;
        time += value * field_units[i];
    }
    return time;
}

static void parse_snc(struct lyrics *lyrics, struct text_reader *reader)
{
    int stamps = 0;

    while (text_reader_next(reader)) {
        const char *text = reader->line;
        int length = reader->length;
        int32_t time = parse_snc_stamp(text, length);

        if (time >= 0) {
            if ((stamps > 0 && !builder_finish(1)) ||
                stamps == NO_STAMP ||
                !lyrics_add_line(lyrics, time, stamps))
                return;
            stamps++;
            builder_start(lyrics, reader);
            text += SNC_STAMP_LENGTH;
            length -= SNC_STAMP_LENGTH;
        }
        if (stamps > 0 && length > 0) {
            if (!builder_is_empty())
                builder_add(" ", 1);
            builder_add(text, length);
        }
    }
    if (stamps > 0)
        builder_finish(1);
}

/* ---- without times ---- */

static void drop_last_lines_that_are_blank(struct lyrics *lyrics)
{
    /* they are still in reverse order */
    while (lyrics->count > 0 && lyrics->lines[0].kind == LINE_BLANK) {
        lyrics->lines++;
        lyrics->count--;
    }
}

static void parse_plain(struct lyrics *lyrics, struct text_reader *reader)
{
    int number = 0;

    while (number < NO_STAMP && text_reader_next(reader)) {
        if (lyrics->count == 0 &&
            leading_spaces(reader->line, reader->length) == reader->length)
            continue;
        if (!lyrics_add_line(lyrics, 0, number++))
            break;
        builder_start(lyrics, reader);
        builder_add(reader->line, reader->length);
        if (!builder_finish(1))
            break;
    }
    drop_last_lines_that_are_blank(lyrics);
}

void parse_text(struct lyrics *lyrics, struct text_reader *reader,
                enum text_format format)
{
    static void (*const parsers[])(struct lyrics *, struct text_reader *) = {
        [FORMAT_LRC] = parse_lrc,
        [FORMAT_SNC] = parse_snc,
        [FORMAT_PLAIN] = parse_plain,
    };

    parsers[format](lyrics, reader);
    lyrics_finish(lyrics, format != FORMAT_PLAIN);
}
