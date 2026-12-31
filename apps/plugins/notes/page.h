/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The open note as rows on the screen: scrolling, the focus, ticking, and
 * moving a row to another place. */
#ifndef NOTES_PAGE_H
#define NOTES_PAGE_H

#include "lib/ui/ui.h"
#include "rows.h"

/* Targets: a row, and by touch what it is moved by */
enum { ID_ROWS = 1000, ID_HANDLES = 20000 };

/* Memory for the rows; and a note has been opened */
void page_open(struct row *memory, int capacity);
/* The note's text or the settings have changed: lay it out again. The rows
 * slide to their new places. The line at `show` gets the focus and is
 * brought into view; -1: the focus stays with its line. */
void page_update(int show);

void page_draw(struct rect r);
/* true: scrolling, the focus or a move used the event */
bool page_event(const struct ui_event *event);
void page_tick(void);

/* The row of a target, or -1; the focused one */
int page_row_of(int target);
int page_focused_row(void);
const struct row *page_row(int row);
int page_row_count(void);
void page_show_row(int row);
void page_focus_first(void);
/* The row lights up for a moment, also where no focus is seen */
void page_mark_found(int row);
bool page_can_move(void);       /* may the note be changed? */

/* Ticks an item and lets the user see that before it sinks */
bool page_tick_item(int row, bool ticked);

/* Ticked items that aren't shown now, and showing them for a while */
int page_hidden_items(void);
void page_reveal_hidden(bool reveal);

/* What the button for a new line says; the note's screen knows */
const char *page_add_label(void);

/* ---- moving a row (page_move.c) ---- */

/* With keys, or with the buttons shown meanwhile: up or down by one row */
void page_move_begin(int row);
void page_move_step(int direction);
void page_move_drop(void);
void page_move_cancel(void);
bool page_is_moving(void);

#endif
