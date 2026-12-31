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
#include "lines.h"
#include "reader_string.h"

#define NARROWEST        40
#define TAB_WIDTH        8
/* White space this wide within a line sets a table's columns apart. */
#define COLUMN_GAP       3
/* Lines may end this much too early, for the sake of a dash or a stop. */
#define SLACK            2
#define IDEOGRAPHIC_SPACE 0x3000

/* ---- Characters ----------------------------------------------------------------- */

static int size_of_character(const char *text, int size)
{
    uint8_t lead = text[0];
    int length = lead >= 0xf0 ? 4 : lead >= 0xe0 ? 3 : lead >= 0xc0 ? 2 : 1;
    return length < size ? length : size;
}

static uint32_t character_at(const char *text, int size)
{
    uint32_t character = (uint8_t)text[0];
    if (size > 1)
        character &= 0x7f >> size;
    for (int i = 1; i < size; i++)
        character = character << 6 | (text[i] & 0x3f);
    return character;
}

/* Chinese and Japanese: no spaces between words. */
static bool needs_no_space(uint32_t character)
{
    return (character >= 0x2e80 && character < 0xa4d0)
        || (character >= 0xff00 && character < 0xff61) || character >= 0x20000;
}

static int columns_of(uint32_t character)
{
    bool is_hangul = character >= 0xac00 && character < 0xd7a4;
    return needs_no_space(character) || is_hangul ? 2 : 1;
}

static bool is_digit(uint32_t character)
{
    return character >= '0' && character <= '9';
}

static bool is_letter(char character)
{
    return (character | 0x20) >= 'a' && (character | 0x20) <= 'z';
}

/* As at the start of a sentence, a verse or a log's line. */
static bool is_fresh_start(uint32_t character)
{
    return (character >= 'A' && character <= 'Z') || is_digit(character) || character == '['
        || (character >= 0xc0 && character < 0xdf) || (character >= 0x391 && character < 0x3aa)
        || (character >= 0x400 && character < 0x430);
}

/* ---- How a line starts ------------------------------------------------------------- */

/* Dashes and quotes of a dialogue, bullets, table rows, headings. */
static bool is_mark(uint32_t character)
{
    static const uint16_t marks[] = {
        '#', '|', '>', '"', '\'', 0xab, 0xb7, 0x2012, 0x2013, 0x2014, 0x2015, 0x2018, 0x201c,
        0x201e, 0x2022, 0x2023, 0x25a0, 0x25aa, 0x25cb, 0x25cf, 0x25e6, 0x300c, 0x300e };
    for (unsigned i = 0; i < sizeof(marks) / sizeof(marks[0]); i++)
        if (marks[i] == character)
            return true;
    return false;
}

/* "-", "12.", "100)", "a)", "Name:" */
static bool is_label(const char *word, int size)
{
    char last = word[size - 1];
    int digits = 0;

    if (size == 1)
        return last == '-' || last == '*' || last == '+';
    if (last == ':')
        return true;
    while (is_digit(word[digits]))
        digits++;
    if (size == 2 && is_letter(word[0]))
        return last == ')';
    return digits && digits <= 3 && digits == size - 1 && (last == '.' || last == ')');
}

/* "----", "====": a line drawn with signs, under a title or between parts. */
static bool is_rule(const char *word, int size)
{
    int same = 1;
    while (same < size && word[same] == word[0])
        same++;
    return size >= 3 && same == size && strchr("-=_*~", word[0]);
}

static bool is_fence(const char *word, int size)
{
    return size >= 3 && (!strncmp(word, "```", 3) || !strncmp(word, "~~~", 3));
}

/* Does the line start something by itself? Also notes when nothing may go on
 * from it. */
static bool starts_alone(struct line_joiner *joiner)
{
    const char *word = joiner->start;
    int size = joiner->start_size;
    bool fence = is_fence(word, size);

    if (fence)
        joiner->in_fence = !joiner->in_fence;
    if (fence || joiner->in_fence || is_rule(word, size)
        || joiner->first == '#' || joiner->first == '|')
        joiner->line.alone = true;
    return joiner->line.alone || is_mark(joiner->first) || is_label(word, size);
}

/* ---- Joining ------------------------------------------------------------------------ */

static void count(uint16_t *numbers, int columns)
{
    numbers[columns > LINES_WIDEST ? LINES_WIDEST + 1 : columns]++;
}

static bool goes_on(struct line_joiner *joiner)
{
    const struct line *before = &joiner->before;

    if (starts_alone(joiner) || !before->columns || before->alone
        || joiner->line.indent > before->indent)
        return false;
    int needed = before->columns + 1 + joiner->line.columns - joiner->line.indent;
    if (joiner->statistics)
    {
        count(joiner->statistics->needed, needed);
        joiner->statistics->pairs++;
        joiner->statistics->fresh += is_fresh_start(joiner->first);
    }
    return joiner->joins_all || (joiner->margin && needed + SLACK > joiner->margin);
}

static void write_text(struct line_joiner *joiner, const char *text, int size)
{
    if (joiner->writer)
        flat_text(joiner->writer, text, size);
}

/* The first word is complete: now it's known what the line is. */
static void start_line(struct line_joiner *joiner)
{
    bool joined = goes_on(joiner);

    if (!joined && joiner->writer)
        flat_paragraph(joiner->writer, FLAT_BODY, 0);
    else if (!joiner->before.ends_wide || !needs_no_space(joiner->first))
        write_text(joiner, " ", 1);
    write_text(joiner, joiner->start, joiner->start_size);
    joiner->started = true;
}

static void end_line(struct line_joiner *joiner)
{
    if (joiner->first && !joiner->started)
        start_line(joiner);
    if (joiner->statistics && joiner->first && !joiner->line.alone)
        count(joiner->statistics->lengths, joiner->line.columns);
    joiner->before = joiner->line;
    joiner->line = (struct line){ 0 };
    joiner->first = 0;
    joiner->gap = joiner->start_size = 0;
    joiner->started = false;
}

static void take_space(struct line_joiner *joiner, uint32_t character)
{
    if (!joiner->first)
    {
        int indent = joiner->line.indent;
        joiner->line.indent += character == '\t' ? TAB_WIDTH - indent % TAB_WIDTH : 1;
        return;
    }
    if (!joiner->started)
        start_line(joiner);
    joiner->gap += character == '\t' ? COLUMN_GAP : 1;
}

static void hold(struct line_joiner *joiner, const char *text, int size)
{
    memcpy(joiner->start + joiner->start_size, text, size);
    joiner->start_size += size;
}

static void take_letter(struct line_joiner *joiner, uint32_t character,
                        const char *text, int size)
{
    struct line *line = &joiner->line;
    bool is_full = joiner->start_size + size > LINES_START;

    if (!joiner->first)
    {
        joiner->first = character;
        line->columns = line->indent;
    }
    else if (!joiner->started && (line->ends_wide || is_full))
        start_line(joiner);
    if (joiner->gap >= COLUMN_GAP)
        line->alone = true;
    line->columns += joiner->gap + columns_of(character);
    line->ends_wide = needs_no_space(character);
    if (!joiner->started)
        hold(joiner, text, size);
    else
    {
        if (joiner->gap)
            write_text(joiner, " ", 1);
        write_text(joiner, text, size);
    }
    joiner->gap = 0;
}

static void take_character(struct line_joiner *joiner, const char *text, int size)
{
    uint32_t character = character_at(text, size);
    bool ends_return = joiner->after_return && character == '\n';

    joiner->after_return = character == '\r';
    if (ends_return)
        return;
    if (character == '\n' || character == '\r')
        end_line(joiner);
    else if (character <= ' ')
        take_space(joiner, character);
    else if (character == IDEOGRAPHIC_SPACE && !joiner->first && joiner->start_size < 12)
    {
        joiner->line.indent += 2;
        hold(joiner, text, size);
    }
    else
        take_letter(joiner, character, text, size);
}

void lines_text(void *context, const char *text, int size)
{
    for (int i = 0; i < size; )
    {
        int length = size_of_character(text + i, size - i);
        take_character(context, text + i, length);
        i += length;
    }
}

void lines_finish(struct line_joiner *joiner)
{
    end_line(joiner);
}

/* ---- Measuring ------------------------------------------------------------------------ */

/* How many lines have more columns than this. */
static int count_past(const uint16_t *numbers, int columns)
{
    int past = 0;
    while (++columns <= LINES_WIDEST + 1)
        past += numbers[columns];
    return past;
}

int lines_margin(const struct line_statistics *statistics)
{
    int lines = count_past(statistics->lengths, -1), margin = NARROWEST;

    /* A few lines are longer: an address, a wide heading. */
    while (margin <= LINES_WIDEST && count_past(statistics->lengths, margin) * 8 > lines)
        margin++;
    int full = count_past(statistics->needed, margin - SLACK);
    bool is_wrapped = statistics->pairs && full * 3 >= statistics->pairs * 2;
    bool is_verse = statistics->fresh * 4 >= statistics->pairs * 3;
    return is_wrapped && !is_verse && margin <= LINES_WIDEST ? margin : 0;
}
