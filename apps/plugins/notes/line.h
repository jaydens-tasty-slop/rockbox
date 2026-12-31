/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What a line of a note is. A note is a text file, and Notes knows a few
 * lines in it; whatever else there is stays as it is.
 *
 *     # Groceries            a heading
 *     - [ ] milk             an item, open
 *     - [x] bread            an item, ticked
 *
 * The lists of the shopping list plugin (.shopper) are written so:
 *
 *     #Bakery                a category: a heading here
 *     !bread                 on the shopping list: open
 *      milk                  (a space) not on it: ticked
 *     $10                    how it was last shown, and with categories? */
#ifndef NOTES_LINE_H
#define NOTES_LINE_H

#include "plugin.h"

enum note_format { FORMAT_MARKDOWN, FORMAT_SHOPPER };

enum line_kind {
    LINE_BLANK, LINE_TEXT, LINE_HEADING, LINE_ITEM,
    LINE_VIEW,                  /* a .shopper's "$" line: never shown */
};

/* Where the parts of a line are in the text */
struct line {
    enum line_kind kind;
    bool is_ticked;
    int indent;                 /* columns before an item or a text */
    int start;
    int mark;                   /* what says if it is ticked; -1: nothing
                                 * does (.shopper) */
    int words;                  /* what the user reads: from here... */
    int end;                    /* ...to here, where the line's end is */
    int next;                   /* the next line */
};

struct line line_at(const char *text, int size, int start,
                    enum note_format format);

/* The mark for an item in this state */
char line_mark(enum note_format format, bool is_ticked);
/* What a new line of that kind begins with */
const char *line_prefix(enum note_format format, enum line_kind kind);

enum note_format format_of_path(const char *path);

#endif
