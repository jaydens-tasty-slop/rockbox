/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What page.c and page_move.c share. */
#ifndef NOTES_PAGE_INTERNAL_H
#define NOTES_PAGE_INTERNAL_H

#include "page.h"

extern struct rows page_rows;

/* In pixels from the start of the note */
int page_row_top(int row);
int page_scroll(void);
void page_scroll_to(int scroll);
struct rect page_area(void);
/* Ticked items go where they belong now; returns where the row is then */
int page_settle(int row);

/* While a row is moved: where a row is instead of at `top` */
int move_shifted_top(int row, int top);
int page_moved_row(void);       /* -1: none */
/* true: a finger has the row, or is on its handle */
bool move_event(const struct ui_event *event);
void move_tick(void);

#endif
