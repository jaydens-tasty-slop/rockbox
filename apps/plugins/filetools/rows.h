/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Rows of lists, beside ui_list_row(). Each has two lines of text. */
#ifndef FILETOOLS_ROWS_H
#define FILETOOLS_ROWS_H

#include "file_kind.h"
#include "lib/ui/ui.h"

int two_line_row_height(void);
/* A name over what there is to say about it */
void draw_name_row(struct rect r, enum ui_icon icon, const char *name,
                   const char *detail);
/* What ui_text_wrapped() needs for a text, or for its first `max_lines` */
int wrapped_height(int width, const char *text, int max_lines);
/* What it is over the value, which has the whole width. `opens`: there is
 * more behind it. */
void draw_fact_row(struct rect r, const char *label, const char *value,
                   bool opens);
/* A name with an amount at its right, over a bar */
void draw_amount_row(struct rect r, enum ui_icon icon, const char *name,
                     const char *amount, int permille);

/* The one large thing of a screen: "12.3" and a small "GB" after it, from the
 * left. As text where a large font leaves no room. */
void draw_large_amount(struct rect r, const char *digits, const char *unit);
/* The outcome of a check: an icon in a disc of the colour */
int verdict_size(void);
void draw_verdict(struct rect r, enum ui_icon icon, ui_color color);

enum ui_icon icon_of_kind(enum file_kind kind);

/* A strip that says long work goes on: as far as it is, or going to and fro
 * if permille is -1. Its height: */
int busy_strip_height(void);
void draw_busy_strip(struct rect r, int permille);

#endif
