/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NOTES_ENCODING_H
#define NOTES_ENCODING_H

#include "plugin.h"

enum encoding {
    ENCODING_UTF8,
    ENCODING_OLD,               /* one of the code pages, Latin-1 say */
    ENCODING_NOT_TEXT,          /* it has zeros, as UTF-16 has too */
};

enum encoding encoding_of(const char *text, int size);

/* Turns the text at the start of the memory into UTF-8, from the player's
 * code page (codepage -1) or from Latin-1 (0). Returns its size then, or -1
 * if the memory may not be enough: four times the text always is. After
 * that the memory holds nothing of use. */
int encoding_to_utf8(char *memory, int capacity, int size, int codepage);

#endif
