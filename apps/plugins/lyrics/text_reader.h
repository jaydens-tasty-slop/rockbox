/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Lines of text from a file or a tag in any encoding. Plain C, tested on a
 * PC (tests/). */
#ifndef LYRICS_TEXT_READER_H
#define LYRICS_TEXT_READER_H

#include <stdbool.h>
#include <stdint.h>

#define TEXT_LINE_MAX 768           /* bytes; a longer line comes in parts */

/* Where the bytes come from. read() returns how many it gave, 0 at the end
 * or after an error. */
struct text_input {
    int (*read)(void *context, void *buffer, int size);
    void *context;
};

enum text_encoding {
    TEXT_UNMARKED,                  /* each line: UTF-8 if it is valid as
                                     * that, else the player's codepage */
    TEXT_CODEPAGE,                  /* the user chose one */
    TEXT_UTF8,
    TEXT_UTF16_LE, TEXT_UTF16_BE,   /* lines are given as UTF-8 */
};

/* The codepage's text as UTF-8, at most `size` bytes; returns how many */
typedef int text_decoder(const char *bytes, int length, char *utf8,
                         int size);

struct text_reader {
    enum text_encoding encoding;
    text_decoder *decoder;

    /* the line read last, as it is in the file (UTF-16: as UTF-8) */
    char line[TEXT_LINE_MAX];
    int length;
    char ending[3];                 /* what ended it: "", "\n", "\r\n"... */
    bool is_continued;              /* the rest of a line that was too long */

    /* the reader's own */
    struct text_input input;
    bool line_is_utf8;
    unsigned char chunk[256], pending[4];
    int chunk_used, chunk_size, pending_count;
};

/* A byte order mark at the start overrules `encoding`; for UTF-16 without one
 * so does what the first letter looks like */
void text_reader_open(struct text_reader *reader, struct text_input input,
                      enum text_encoding encoding, text_decoder *decoder);
/* false: there are no more */
bool text_reader_next(struct text_reader *reader);
/* The same for the texts of a tag, which end at a 0 and may have line ends
 * within them */
bool text_reader_next_string(struct text_reader *reader);
/* `size` bytes as they are, after such a text; false: there aren't as many */
bool text_reader_bytes(struct text_reader *reader, unsigned char *bytes,
                       int size);
/* Part of the line as clean UTF-8: no control characters, nothing invalid,
 * a line end as a space.
 * Not terminated. Returns its length, at most `size`. */
int text_reader_decode(const struct text_reader *reader, const char *part,
                       int length, char *utf8, int size);

#endif
