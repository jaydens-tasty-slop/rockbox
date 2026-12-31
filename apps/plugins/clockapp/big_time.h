/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A running time in large digits, as high as its area allows. Its height
 * depends on how long the text is and not on which digits are in it, so it
 * stands still while it runs. */
#ifndef CLOCK_BIG_TIME_H
#define CLOCK_BIG_TIME_H

#include "lib/ui/ui.h"

/* The height the text gets in this room */
int big_time_height(struct rect r, const char *text);
void big_time_draw(struct rect r, const char *text, ui_color color,
                   enum ui_align align);
/* The text was `before`: draw again what is different */
void big_time_redraw(struct rect r, const char *before, const char *now,
                     enum ui_align align);

#endif
