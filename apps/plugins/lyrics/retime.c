/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <string.h>
#include "retime.h"

#define BYTE_ORDER_MARK "\xEF\xBB\xBF"

static bool write_text(const struct text_output *output, const char *text)
{
    int length = 0;

    while (text[length])
        length++;
    return output->write(output->context, text, length);
}

static bool write_stamp(const struct text_output *output, char bracket,
                        struct stamp stamp)
{
    char text[STAMP_TEXT];

    return output->write(output->context, text,
                         stamp_write(text, bracket, &stamp));
}

/* ---- a copy of a file ---- */

struct copy {
    const struct lyrics *lyrics;
    int later;
    const struct text_reader *reader;
    const struct text_output *output;
    int stamps;                     /* how many are written */
    int near;                       /* the line of the last one: the next
                                     * is probably after it */
};

static int32_t not_before_start(int32_t time)
{
    return time > 0 ? time : 0;
}

/* The next stamp's new time; `old`: the file's */
static int32_t new_time(struct copy *copy, int32_t old)
{
    const struct lyrics *lyrics = copy->lyrics;
    int stamp = copy->stamps++;

    for (int i = 0; i < lyrics->count && stamp < NO_STAMP; i++) {
        int line = (copy->near + i) % lyrics->count;
        if (lyrics->lines[line].stamp == stamp) {
            copy->near = line;
            return not_before_start(lyrics->lines[line].time + copy->later);
        }
    }
    /* it isn't in memory: there was no room */
    return not_before_start(old - lyrics->offset + copy->later);
}

static bool copy_bytes(const struct copy *copy, const char *bytes, int length)
{
    return length == 0 ||
           copy->output->write(copy->output->context, bytes, length);
}

/* The rest of a line; its words move by as much as the line did */
static bool copy_words(const struct copy *copy, const char *text, int length,
                       int32_t moved)
{
    struct stamp stamp;
    int copied = 0, position = 0;

    while (position < length) {
        if (!stamp_read_any(text + position, length - position, &stamp)) {
            position++;
            continue;
        }
        stamp.time += moved;
        if (!copy_bytes(copy, text + copied, position - copied) ||
            !write_stamp(copy->output, text[position], stamp))
            return false;
        position += stamp.length;
        copied = position;
    }
    return copy_bytes(copy, text + copied, length - copied);
}

static bool copy_lrc_line(struct copy *copy)
{
    const char *line = copy->reader->line;
    int length = copy->reader->length, position;
    struct stamp stamp;
    int32_t moved = 0;
    bool is_first = true;

    if (!parse_first_stamp(line, length, &position, &stamp))
        return copy_bytes(copy, line, length);
    if (!copy_bytes(copy, line, position))
        return false;
    do {
        int32_t old = stamp.time;
        stamp.time = new_time(copy, old);
        if (is_first)
            moved = stamp.time - old;
        is_first = false;
        if (!write_stamp(copy->output, '[', stamp))
            return false;
        position += stamp.length;
    } while (stamp_read(line + position, length - position, '[', &stamp));
    return copy_words(copy, line + position, length - position, moved);
}

static bool copy_snc_line(struct copy *copy)
{
    static const int field_units[] = { 3600000, 60000, 1000, 10 };
    const char *line = copy->reader->line;
    int length = copy->reader->length;
    int32_t time = parse_snc_stamp(line, length);
    char digits[SNC_DIGITS];

    if (time < 0)
        return copy_bytes(copy, line, length);
    time = new_time(copy, time);
    for (int i = 0; i < 4; i++) {
        digits_write(digits + 2 * i, time / field_units[i], 2);
        time %= field_units[i];
    }
    return copy_bytes(copy, line, SNC_DIGITS_AT) &&
           copy_bytes(copy, digits, SNC_DIGITS) &&
           copy_bytes(copy, line + SNC_DIGITS_AT + SNC_DIGITS,
                      length - SNC_DIGITS_AT - SNC_DIGITS);
}

static bool copy_line(struct copy *copy, enum text_format format)
{
    const struct text_reader *reader = copy->reader;

    if (reader->is_continued)
        return copy_bytes(copy, reader->line, reader->length);
    return format == FORMAT_SNC ? copy_snc_line(copy) : copy_lrc_line(copy);
}

bool retime_file(const struct lyrics *lyrics, int later,
                 struct text_reader *reader, enum text_format format,
                 const struct text_output *output)
{
    struct copy copy = { .lyrics = lyrics, .later = later,
                         .reader = reader, .output = output };
    bool is_marked = reader->encoding == TEXT_UTF8 ||
                     reader->encoding == TEXT_UTF16_LE ||
                     reader->encoding == TEXT_UTF16_BE;

    if (is_marked && !write_text(output, BYTE_ORDER_MARK))
        return false;
    while (text_reader_next(reader)) {
        if (format == FORMAT_LRC && !reader->is_continued &&
            parse_is_offset_tag(reader->line, reader->length))
            continue;                   /* with its line end */
        if (!copy_line(&copy, format) || !write_text(output, reader->ending))
            return false;
    }
    return true;
}

/* ---- a new file ---- */

static bool write_tag(const struct text_output *output, const char *name,
                      const char *value)
{
    return !value || !value[0] ||
           (write_text(output, name) && write_text(output, value) &&
            write_text(output, "]\n"));
}

/* The line's text, with a stamp before each word that has one */
static bool write_line_text(const struct lyrics *lyrics, int32_t line_time,
                            const struct lyric_line *line,
                            const struct text_output *output)
{
    const char *text = lyrics_text(lyrics, line);
    const struct lyric_word *words = lyrics_words(lyrics, line);
    int position = 0;

    for (int i = 0; i < line->word_count; i++) {
        struct stamp stamp = { .time = line_time + words[i].time };
        int length = words[i].start - position;
        if ((length > 0 && !output->write(output->context, text + position,
                                          length)) ||
            !write_stamp(output, '<', stamp))
            return false;
        position = words[i].start;
    }
    return write_text(output, text + position);
}

bool write_lrc_file(const struct lyrics *lyrics, int later,
                    const char *title, const char *artist,
                    const struct text_output *output)
{
    if (!write_text(output, BYTE_ORDER_MARK) ||
        !write_tag(output, "[ti:", title) ||
        !write_tag(output, "[ar:", artist))
        return false;
    for (int i = 0; i < lyrics->count; i++) {
        const struct lyric_line *line = &lyrics->lines[i];
        struct stamp stamp = { .time = not_before_start(line->time + later) };

        if (line->stamp == NO_STAMP || (line->kind == LINE_BLANK &&
                                        !lyrics->is_timed))
            continue;
        if (!write_stamp(output, '[', stamp) ||
            !write_line_text(lyrics, stamp.time, line, output) ||
            !write_text(output, "\n"))
            return false;
    }
    return true;
}
