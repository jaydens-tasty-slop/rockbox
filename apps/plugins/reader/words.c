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
#include "words.h"
#include "invisible_chars.h"
#include "reader_string.h"
#include "xml.h"

/* Languages without spaces: this many at a time can be read at a glance. */
#define SMALL_GROUP      4
#define LONGEST_SENTENCE 400

/* Reads on to the next character of the text itself, which is at *start. *gap:
 * there was a space (perhaps one without width), a line's end or a paragraph's in between. */
static int next_letter(struct layout *layout, uint32_t *offset, uint32_t *start, bool *gap)
{
    *gap = false;
    for (;;)
    {
        *start = *offset;
        int character = layout_character(layout, offset);
        int mark_size = layout_mark_size(character);
        *offset += mark_size;
        bool is_left_out = layout_is_left_out(character);
        if (!mark_size && (character == LAYOUT_END || (character > ' ' && !is_left_out)))
            return character;
        if (character != FLAT_STYLE && character != FLAT_LINK && character != FLAT_LINK_END
            && (!is_left_out || character == ZERO_WIDTH_SPACE))
            *gap = true;
    }
}

static bool is_ideograph(int character)
{
    return (character >= 0x2e80 && character < 0xa4d0) || character >= 0x20000;
}

static bool is_one_of(int character, const uint16_t *list)
{
    while (*list && *list != character)
        list++;
    return *list;
}

static enum word_pause pause_after(int character)
{
    static const uint16_t sentence_ends[] = { '.', '!', '?', 0x2026, 0x3002, 0xff01, 0xff1f, 0 };
    static const uint16_t short_stops[] = { ',', ';', ':', 0x2013, 0x2014, 0x3001, 0xff0c, 0 };

    if (is_one_of(character, sentence_ends))
        return PAUSE_LONG;
    return is_one_of(character, short_stops) ? PAUSE_SHORT : PAUSE_NONE;
}

/* Quotes and brackets after a full stop don't change the pause. */
static bool is_closing(int character)
{
    static const uint16_t closing[] = { '"', '\'', ')', ']', 0xbb, 0x2019, 0x201d, 0x300d, 0 };
    return is_one_of(character, closing);
}

bool words_next(struct layout *layout, uint32_t *offset, struct word *word)
{
    uint32_t next = *offset;
    int size = 0, ideographs = 0;

    word->letters = 0;
    word->is_right_to_left = false;
    word->pause = PAUSE_NONE;
    while (size + 4 < (int)sizeof(word->text))
    {
        bool gap;
        uint32_t start;
        int letter = next_letter(layout, &next, &start, &gap);

        bool is_mark = letter != LAYOUT_END && word->letters
                       && (io_is_mark(letter) || is_invisible_char(letter));
        bool is_full = word->letters == WORD_LETTERS || ideographs == SMALL_GROUP;
        if (letter == LAYOUT_END || (gap && word->letters) || (is_full && !is_mark))
            break;
        if (!word->letters)
            word->start = start;
        size += xml_put_utf8(word->text + size, letter);
        word->letters += !is_mark;
        word->is_right_to_left |= layout_is_right_to_left(letter);
        ideographs += is_ideograph(letter);
        if (!is_closing(letter) && !is_mark)
            word->pause = pause_after(letter);
        *offset = next;
        if (ideographs && word->pause)
            break;
    }
    word->text[size] = '\0';
    return word->letters > 0;
}

/* Is offset not past the second word from start on? */
static bool is_near(struct layout *layout, uint32_t start, uint32_t offset)
{
    struct word word;
    return !words_next(layout, &start, &word) || !words_next(layout, &start, &word)
        || start >= offset;
}

uint32_t words_sentence_before(struct layout *layout, uint32_t offset)
{
    uint32_t from = layout_paragraph(layout, offset);
    struct word word;

    if (from && is_near(layout, from, offset))
        from = layout_paragraph(layout, from - 1);
    if (offset - from > LONGEST_SENTENCE)
    {
        /* Any place will do to start from: the next word's start, or in a text
         * without spaces the next character's. */
        from = offset - LONGEST_SENTENCE;
        while (layout_is_inside_character(layout, from))
            from++;
        for (uint32_t at = from; at < offset; )
            if (layout_character(layout, &at) == ' ')
            {
                from = at;
                break;
            }
    }
    uint32_t sentence = from, at = from;
    while (words_next(layout, &at, &word) && at < offset)
        if (word.pause == PAUSE_LONG && !is_near(layout, at, offset))
            sentence = at;
    return sentence;
}
