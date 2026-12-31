/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A password as it is shown: dots, or its text. */
#ifndef KEYBOX_FIELD_H
#define KEYBOX_FIELD_H

#include "lib/ui/ui.h"

/* ui_header() with the shorter title where the other doesn't fit */
void draw_title(struct rect *area, const char *title, const char *shorter);
/* The same for ui_button() */
void draw_button(struct rect r, const char *label, const char *shorter,
                 enum ui_button_style style, int id);

/* What stands for a password: not how long it is */
#define HIDDEN_DOTS 8

/* How many characters: one can be several bytes */
int count_characters(const char *text);
void draw_dots(struct rect r, int count, ui_color color);
/* All of a text without a space to break it at, in as many lines as it
 * takes; returns their height */
int draw_long_text(struct rect r, const char *text, ui_color color);

#endif
