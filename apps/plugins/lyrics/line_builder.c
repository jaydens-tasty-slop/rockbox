/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <stdlib.h>
#include <string.h>
#include "line_builder.h"

struct line_builder *builder;


void builder_start(struct lyrics *lyrics, const struct text_reader *reader)
{
    builder->lyrics = lyrics;
    builder->reader = reader;
    builder->text = lyrics_text_room(lyrics, &builder->room);
    builder->length = builder->word_count = 0;
}

static void drop_leading_spaces(void)
{
    int count = 0;

    while (count < builder->length && builder->text[count] == ' ')
        count++;
    builder->length -= count;
    memmove(builder->text, builder->text + count, builder->length);
}

void builder_add(const char *part, int length)
{
    bool was_empty = builder->length == 0;

    if (!builder->text)
        return;
    builder->length += text_reader_decode(builder->reader, part, length,
                                         builder->text + builder->length,
                                         builder->room - builder->length);
    if (was_empty)
        drop_leading_spaces();
}

void builder_add_word(int32_t time)
{
    struct lyric_word word = { time, builder->length };

    if (abs(time) > WORD_TIME_MAX || builder->length > WORD_START_MAX)
        return;
    if (builder->word_count == 0 && builder->length > 0)
        /* what is before the first stamp starts with the line */
        builder->words[builder->word_count++] = (struct lyric_word){ 0, 0 };
    if (builder->word_count < MAX_LINE_WORDS)
        builder->words[builder->word_count++] = word;
}

bool builder_is_empty(void)
{
    return builder->length == 0;
}

static void trim_end(void)
{
    while (builder->length > 0 && builder->text[builder->length - 1] == ' ')
        builder->length--;
    for (int i = builder->word_count - 1;
         i >= 0 && builder->words[i].start > builder->length; i--)
        builder->words[i].start = builder->length;
}

bool builder_finish(int line_count)
{
    trim_end();
    if (builder->word_count == 1 && builder->words[0].start == 0)
        builder->word_count = 0;         /* no more than the line's own */
    return lyrics_set_text(builder->lyrics, line_count, builder->length,
                           builder->words, builder->word_count);
}
