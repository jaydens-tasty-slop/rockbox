/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Letters in UTF-8 text. Needs nothing of the plugin API. */
#ifndef PLUGIN_UI_UTF8_H
#define PLUGIN_UI_UTF8_H

#include <stdbool.h>
#include <stddef.h>

/* Is this a later byte of a letter, not its first? */
static inline bool ui_utf8_is_inside(const char *text)
{
    return (*text & 0xc0) == 0x80;
}

/* The letter that begins here. One of four bytes loses its highest bits. */
unsigned ui_utf8_at(const char *text);

/* The bytes of the letter that begins here, if it is a valid one within the
 * `left` bytes; 0: it isn't */
int ui_utf8_size(const char *text, int left);

/* Where to cut a text that goes on after `length` bytes: there, or before the
 * letter that this is inside of */
size_t ui_utf8_cut(const char *text, size_t length);

/* rb->strlcpy(), but cut at a whole letter. false: it was cut */
bool ui_utf8_copy(char *to, const char *from, size_t size);

/* Nothing but spaces, or nothing at all? */
bool ui_is_blank(const char *text);

#endif
