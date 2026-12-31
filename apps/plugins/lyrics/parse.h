/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The text formats. Plain C, tested on a PC (tests/). */
#ifndef LYRICS_PARSE_H
#define LYRICS_PARSE_H

#include "lyrics.h"
#include "stamps.h"
#include "text_reader.h"

enum text_format {
    FORMAT_LRC,                     /* [mm:ss.xx]line, with words' times in
                                     * < > (or [ ]) if it has them */
    FORMAT_SNC,                     /* a stamp alone on its line, then text
                                     * up to the next */
    FORMAT_PLAIN,                   /* no times */
};

/* Reads all of it into lyrics that lyrics_clear() has emptied. Without a
 * single line in that format they stay empty. */
void parse_text(struct lyrics *lyrics, struct text_reader *reader,
                enum text_format format);

/* The first of a line's stamps that is at its start, after spaces; false:
 * there is none. A line can have several, one after the other. */
bool parse_first_stamp(const char *line, int length, int *start,
                       struct stamp *stamp);
/* Is this the tag that shifts the whole song? */
bool parse_is_offset_tag(const char *line, int length);

/* .snc's stamps */
enum { SNC_STAMP_LENGTH = 12, SNC_DIGITS_AT = 2, SNC_DIGITS = 8 };
/* The time in ms, or -1 */
int32_t parse_snc_stamp(const char *line, int length);

#endif
