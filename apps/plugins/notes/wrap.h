/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Breaking a line of a note into lines of the screen. */
#ifndef NOTES_WRAP_H
#define NOTES_WRAP_H

#include "plugin.h"

/* The most bytes of one line on the screen */
#define SCREEN_LINE 160

/* The user's font may have changed: measure it again */
void wrap_load_font(void);

/* How many of the `length` bytes go on one line of `width` pixels: up to a
 * space, or within a word that is wider than the line. At least one
 * character. */
int wrap_length(const char *text, int length, int width);
/* The lines it takes: at least one */
int wrap_count(const char *text, int length, int width);
/* The spaces between two lines on the screen are not drawn */
int wrap_skip_spaces(const char *text, int length, int i);

#endif
