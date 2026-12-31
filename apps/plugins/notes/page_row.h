/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A row of the open note: its height, and drawing it. */
#ifndef NOTES_PAGE_ROW_H
#define NOTES_PAGE_ROW_H

#include "lib/ui/ui.h"
#include "rows.h"

struct row_look {
    bool is_focused, is_pressed;
    bool is_moving;             /* in the hand: above the others */
    int ticked;                 /* 0..256, how far its tick is */
};

/* rows_options.measure: the width is the page's */
void row_use_page_width(int width);
int row_measure(const struct document *document, const struct line *line);

int row_height(const struct row *row);
void row_draw(struct rect r, const struct row *row,
              const struct row_look *look);

/* By touch, what an item is moved by; empty for other rows */
struct rect row_handle(struct rect r, const struct row *row);

#endif
