/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Lyrics in a song's ID3v2 tag. Plain C, tested on a PC (tests/). */
#ifndef LYRICS_TAG_LYRICS_H
#define LYRICS_TAG_LYRICS_H

#include "lyrics.h"
#include "text_reader.h"

struct tag_file {
    struct text_input input;        /* the song's file, from its start */
    /* Move on by this many bytes; false: can't */
    bool (*skip)(void *context, int32_t bytes);
};

/* What to look for, the best first. Each look reads the file anew. */
enum tag_look {
    TAG_TIMED_WORDS,                /* SYLT, whose line ends are marked */
    TAG_TIMED_LINES,                /* SYLT with a line in each entry */
    TAG_TEXT_WITH_STAMPS,           /* USLT holding a .lrc file */
    TAG_PLAIN_TEXT,                 /* USLT */
    TAG_LOOKS
};

struct tag_reading {
    enum text_encoding encoding;    /* TEXT_UNMARKED or TEXT_CODEPAGE: for
                                     * text the tag calls Latin-1 */
    text_decoder *decoder;
    int frame_microseconds;         /* of an MPEG frame, for tags that count
                                     * time in those */
};

/* Into lyrics that lyrics_clear() has emptied; they stay so if the tag has
 * nothing of that kind. `reader` is memory to work with. */
void tag_lyrics_read(struct lyrics *lyrics, struct text_reader *reader,
                     const struct tag_file *file, enum tag_look look,
                     const struct tag_reading *reading);

#endif
