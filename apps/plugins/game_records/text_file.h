/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A file of text, read through a small window, so its size doesn't matter;
 * and text of it for people. Plain C, tested natively: chess_games/tests,
 * go_games/tests.
 */
#ifndef TEXT_FILE_H
#define TEXT_FILE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define TEXT_WINDOW     4096

/* Reads up to `size` bytes at `offset`; returns how many, or -1 */
typedef int (*text_read_function)(void *context, uint32_t offset, void *to,
                                  int size);

struct text_file
{
    text_read_function read;
    void *context;
    uint32_t size;              /* the file's */
    bool failed;                /* a part could not be read; it seems to end */
    /* its own */
    uint32_t window_start, window_length;
    uint8_t window[TEXT_WINDOW];
};

void text_open(struct text_file *text, text_read_function read, void *context,
               uint32_t size);
/* The byte at an offset, -1 after the end */
int text_byte(struct text_file *text, uint32_t offset);
bool text_follows(struct text_file *text, uint32_t at, const char *string);
/* Where the text begins: some files have a byte order mark before it */
uint32_t text_first(struct text_file *text);
bool text_is_line_start(struct text_file *text, uint32_t at);

/* The games of a file, found one after the other */
struct text_index
{
    uint32_t *starts;           /* the caller's memory */
    int count, room;
    bool is_done;
    bool is_full;               /* the file has more games than there is room */
};

void text_index_start(struct text_index *index, uint32_t *starts, int room);
void text_index_add(struct text_index *index, uint32_t start);

/* ---- Text for people ---- */

/* How a piece of the file is to be read */
enum text_style
{
    TEXT_PGN_COMMENT,           /* its [%commands] are left out */
    TEXT_PGN_TAG,               /* with \" and \\ in it */
    TEXT_SGF,                   /* a \ before anything; none before a new line,
                                 * which then is not there either */
};

/* Collects text as UTF-8, with single spaces, cut at a whole character */
struct text_writer
{
    char *out;                  /* NULL: only find out if there is any */
    int size, length;
    bool has_text, space_waits, is_cut;
    bool keeps_lines;           /* set it after the start: new lines stay */
    int lines_wait;
    bool in_command;            /* in a [%clk 0:01:02] */
};

void text_writer_start(struct text_writer *writer, char *out, int size);
/* A piece of the file, UTF-8 or Latin-1 */
void text_write_piece(struct text_writer *writer, struct text_file *text,
                      uint32_t start, int length, enum text_style style);
void text_write_string(struct text_writer *writer, const char *string);

bool text_same(const char *a, const char *b);

#endif /* TEXT_FILE_H */
