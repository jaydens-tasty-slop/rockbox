/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What a note looks like: which lines are shown, and in what order. Ticked
 * items sink below the open ones around them, or are hidden; the file keeps
 * its order. No drawing. */
#ifndef NOTES_ROWS_H
#define NOTES_ROWS_H

#include "document.h"

enum row_type {
    ROW_ITEM, ROW_TEXT, ROW_HEADING, ROW_BLANK,
    /* These are no lines of the note */
    ROW_ADD,                    /* a new line, for players with keys */
    ROW_HIDDEN,                 /* how many ticked items are not shown */
    ROW_EARLIER, ROW_LATER,     /* more of a large file */
    ROW_CUT,                    /* there are more lines than rows */
};

struct row {
    uint32_t offset : 16;       /* where its line starts */
    uint32_t lines : 12;        /* on the screen */
    uint32_t type : 4;          /* enum row_type */
};

enum ticked_place { TICKED_SINK, TICKED_STAY, TICKED_HIDE, TICKED_PLACES };

struct rows {
    struct row *list;
    int count, capacity;
    int hidden_items;
};

struct rows_options {
    enum ticked_place ticked;
    bool without_headings;
    int title;                  /* a line that is shown elsewhere; or -1 */
    /* the lines on the screen that a line of the note takes */
    int (*measure)(const struct document *document, const struct line *line);
};

void rows_build(struct rows *rows, const struct document *document,
                const struct rows_options *options);
/* A row that is no line of the note, at the end */
void rows_add(struct rows *rows, enum row_type type);

static inline bool row_is_line(const struct row *row)
{
    return row->type <= ROW_BLANK;
}

/* The row of the line that starts there, or -1 */
int rows_find(const struct rows *rows, int offset);
/* `added` bytes have come in at `offset`, and nothing else has changed */
void rows_shift(struct rows *rows, int offset, int added);

#endif
