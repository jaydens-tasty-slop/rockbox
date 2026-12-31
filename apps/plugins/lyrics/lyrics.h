/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A song's lyrics: lines with times, in the order they are sung. Plain C,
 * tested on a PC (tests/).
 *
 * They live in one piece of memory of a fixed size. Text and words fill it
 * from the start and the lines from the end. What doesn't fit is left out
 * and `is_full` says so. */
#ifndef LYRICS_LYRICS_H
#define LYRICS_LYRICS_H

#include <stdbool.h>
#include <stdint.h>

#define NO_STAMP        0xFFFF      /* the line isn't one of the file's */
#define NO_TEXT         0xFFFF
#define MAX_LINE_WORDS  96

/* A part of a line that is sung from a time of its own on. The last one may
 * be empty: it says when the line ends. */
struct lyric_word {
    int32_t time : 21;              /* ms after the line's time */
    uint32_t start : 11;            /* byte in the line's text */
};
#define WORD_TIME_MAX   0xFFFFF
#define WORD_START_MAX  0x7FF

enum line_kind {
    LINE_SUNG,
    LINE_SECOND,                    /* at the same time as the one before:
                                     * a translation, or another voice */
    LINE_BLANK,                     /* only sets verses apart */
    LINE_BREAK,                     /* the music plays on alone for a while */
};

struct lyric_line {
    int32_t time;                   /* ms */
    uint16_t text, length;          /* where the text is, with a 0 after it */
    uint16_t words;                 /* where its words are */
    uint8_t word_count;             /* 0: only the line's time is known */
    uint8_t kind;                   /* enum line_kind */
    uint16_t stamp;                 /* its stamp's number in the file */
    /* the layout's (layout.c) */
    uint8_t rows;                   /* while reading: its text_sum() */
    uint8_t size : 2, narrower : 6;
};

struct lyrics {
    char *memory;
    int size, used;
    struct lyric_line *lines;
    int count;
    bool is_timed;
    bool is_full;                   /* the rest was left out */
    bool skips_words;               /* set after lyrics_clear(): only lines
                                     * have times, for less memory */
    int offset;                     /* the file's offset tag, in ms: lines
                                     * come this much sooner. It is in the
                                     * lines' times already. */
    uint16_t title, artist;         /* as the file has them, or NO_TEXT */
};

/* `memory` is aligned for an int32_t; of more than 64 KiB the rest isn't
 * used */
void lyrics_clear(struct lyrics *lyrics, void *memory, int size);

const char *lyrics_text(const struct lyrics *lyrics,
                        const struct lyric_line *line);
const struct lyric_word *lyrics_words(const struct lyrics *lyrics,
                                      const struct lyric_line *line);
/* When the word after `word` starts, in ms after the line's time; for the
 * last one, when the next line does */
int32_t lyrics_word_end(const struct lyrics *lyrics, int line, int word);

/* The line that comes after this one and its second lines; `count` after the
 * last */
int lyrics_following(const struct lyrics *lyrics, int line);

/* The line that is on at `time`, never a blank or second one; -1: there are
 * none */
int lyrics_line_at(const struct lyrics *lyrics, int32_t time);
/* The next line that is sung, `step` 1 or -1 from this one, or -1 */
int lyrics_next_sung(const struct lyrics *lyrics, int line, int step);

/* Tap along: a line without a time yet */
#define TIME_UNKNOWN    (-1)
/* Give these times, spread evenly between those that have one and the
 * song's end */
void lyrics_spread_times(struct lyrics *lyrics, int32_t end);

/* ---- building (parse.c, tag_lyrics.c) ---- */

/* Begin a line; several in a row share the text that comes next */
bool lyrics_add_line(struct lyrics *lyrics, int32_t time, int stamp);
/* The last ones again: they got no text */
void lyrics_drop_lines(struct lyrics *lyrics, int count);
/* Room for a text; NULL: none is left. Give it back with its length by
 * lyrics_keep_text(), which returns where the text is, or NO_TEXT. */
char *lyrics_text_room(struct lyrics *lyrics, int *room);
uint16_t lyrics_keep_text(struct lyrics *lyrics, int length);
/* The text and words of the last `count` lines; false: no room, and these
 * lines are gone */
bool lyrics_set_text(struct lyrics *lyrics, int count, int length,
                     const struct lyric_word *words, int word_count);
/* All are read: sort them and find the breaks */
void lyrics_finish(struct lyrics *lyrics, bool is_timed);

#endif
