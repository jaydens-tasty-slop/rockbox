/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Drawing expressions and results. */
#ifndef CALC_DISPLAY_H
#define CALC_DISPLAY_H

#include "lib/ui/ui.h"
#include "editor.h"

enum { EXPRESSION_NO_CURSOR = -1 };

/* One line, at the right. One that is too long shows the part around the
 * cursor. `cursor` is between tokens, or EXPRESSION_NO_CURSOR. */
void expression_draw(struct rect r, const char *tokens, int cursor,
                     ui_color color);
/* The same from the left, without a cursor; the end is cut off */
int expression_width(const char *tokens);
void expression_draw_left(struct rect r, const char *tokens, ui_color color);
/* The place between tokens nearest to x, in the same rectangle */
int expression_cursor_at(struct rect r, const char *tokens, int cursor, int x);

/* A number as large as fits, at the right: "1,234.5", or "1.5E20" written as
 * a power of ten */
void number_draw(struct rect r, const char *text, ui_color color);
/* The number for speech, added to `words`: 1.5E-20 as 1.5 times 10 ... */
void number_add_words(char *words, size_t size, const char *text);


/* What a token looks like, for labels too. It lasts until the next call. */
const char *token_label(char token);

#endif
