/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The text of a note in memory, byte for byte as in its file, and the
 * changes to it. A change touches the bytes it is about and no others: line
 * ends, indents and lines Notes doesn't know stay as they are.
 *
 * Places in the text are offsets, and a line is known by where it starts. */
#ifndef NOTES_DOCUMENT_H
#define NOTES_DOCUMENT_H

#include "line.h"

/* Offsets fit in 16 bits (rows.h) */
#define MOST_TEXT 65000

/* `removed` bytes at `offset` gave way to `added` */
struct change { int offset, removed, added; };

struct document {
    char *text;
    int size, capacity;
    int first;                  /* the first line: after a BOM */
    enum note_format format;
    char line_end[3];           /* as in the file's first line */
    unsigned version;           /* counts the changes */

    struct change last_change;
    /* The bytes it removed are at the end of the memory, if they fitted */
    bool can_undo, undo_is_redo;
};

/* `size` bytes of text are in the memory already */
void document_open(struct document *document, char *memory, int capacity,
                   int size, enum note_format format);

struct line document_line(const struct document *document, int start);
/* The line and those under it that are indented more: where they end */
int document_block_end(const struct document *document, int start);

/* The words of the first line, if it can be a title (an item can't): cut to
 * `size`. Returns where the line starts, or -1. */
int document_title(const struct document *document, char *title, int size);
void document_count_items(const struct document *document, int *open,
                          int *ticked);

/* Copies what the user reads in a line. false: it is longer than that */
bool document_words(const struct document *document, int start, char *words,
                    int size);
/* The most bytes a line's words may have */
int document_most_words(const struct document *document);

/* ---- changes. false: no room, and nothing has changed ---- */

bool document_set_ticked(struct document *document, int start, bool ticked);
bool document_set_all_ticked(struct document *document, bool ticked);
/* Ticked items with all that is under them, unless something open is.
 * Returns how many items went. */
int document_remove_ticked(struct document *document);

bool document_set_words(struct document *document, int start,
                        const char *words);
/* A new line before the one at `at` (or at the end), indented as the line
 * at `like`; -1: not indented. Returns where it starts, or -1: no room. */
int document_insert(struct document *document, int at, enum line_kind kind,
                     int like, const char *words);
/* Where a new line of that kind goes if nothing else is said: an item after
 * the last item */
int document_place_for(const struct document *document, enum line_kind kind);
bool document_remove(struct document *document, int start);
/* A line's words go to the end of the line above */
bool document_join_above(struct document *document, int start);
/* An item becomes a text, and a text an open item */
bool document_switch_kind(struct document *document, int start);

/* The block at `start` goes before the line at `to`, which isn't in it.
 * Returns where it starts then. */
int document_move(struct document *document, int start, int to);

/* A .shopper's own settings: how the old plugin will show it */
struct shopper_view { bool only_wanted, categories; };
struct shopper_view document_view(const struct document *document);
bool document_set_view(struct document *document, struct shopper_view view);

/* Takes back the last change; once more, and it is there again */
void document_undo(struct document *document);

#endif
