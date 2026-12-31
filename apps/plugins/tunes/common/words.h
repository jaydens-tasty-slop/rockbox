/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TUNES_WORDS_H
#define TUNES_WORDS_H

#include "plugin.h"
#include "lib/ui/ui_texts.h"

/* Text from a file, in whatever character set it is, made fit to show: valid
 * UTF-8, no control characters, no spaces at its end. '\r' and '\n' end a
 * line if `lines`, else they are spaces. Always ends with '\0'. */
void clean_text(char *clean, size_t size, const char *raw, size_t length,
                bool lines);

/* As strchr(): the first in the text, or NULL */
char *find_character(char *text, char character);

/* Add formatted text at the end of `text`. false: no room was left. */
bool add_text(char *text, size_t size, const char *format, ...)
    ATTRIBUTE_PRINTF(3, 4);

/* The same with a number and its word, "4 channels". `plural` is the first of
 * its forms, as for ui_plural(). */
bool add_count(char *text, size_t size, int plural, int number);
/* Two of them, in a text with {1} and {2} */
bool add_counts(char *text, size_t size, ui_text_id both,
                int first, int first_number, int second, int second_number);

#endif
