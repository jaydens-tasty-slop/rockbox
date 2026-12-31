/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Lyrics files with new times. Plain C, tested on a PC (tests/). */
#ifndef LYRICS_RETIME_H
#define LYRICS_RETIME_H

#include "lyrics.h"
#include "parse.h"
#include "text_reader.h"

struct text_output {
    /* false: it couldn't write all of it */
    bool (*write)(void *context, const void *bytes, int size);
    void *context;
};

/* Copy a .lrc or .snc file, each stamp with the time its line has in
 * `lyrics`, `later` ms later. All else stays as it is, but for an offset
 * tag, which is in the times then, and UTF-16, which becomes UTF-8. */
bool retime_file(const struct lyrics *lyrics, int later,
                 struct text_reader *reader, enum text_format format,
                 const struct text_output *output);

/* Write lyrics that came without times, or from a tag, as a .lrc file */
bool write_lrc_file(const struct lyrics *lyrics, int later,
                    const char *title, const char *artist,
                    const struct text_output *output);

#endif
