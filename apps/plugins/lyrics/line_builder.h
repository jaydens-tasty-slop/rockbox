/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A line's text and words, put together from the parts between its stamps. */
#ifndef LYRICS_LINE_BUILDER_H
#define LYRICS_LINE_BUILDER_H

#include "lyrics.h"
#include "text_reader.h"

/* Its memory, set before anything is read: it is only needed until then, so
 * the app lends some that has another use afterwards */
struct line_builder {
    struct lyrics *lyrics;
    const struct text_reader *reader;
    char *text;                         /* NULL: no room */
    int room, length;
    struct lyric_word words[MAX_LINE_WORDS];
    int word_count;
};
extern struct line_builder *builder;

/* One line is built at a time, after lyrics_add_line() */
void builder_start(struct lyrics *lyrics, const struct text_reader *reader);
void builder_add(const char *part, int length);
/* What is added next starts at `time`, in ms after the line's */
void builder_add_word(int32_t time);
bool builder_is_empty(void);
/* It is the text of the last `line_count` lines. false: no room for more. */
bool builder_finish(int line_count);

#endif
