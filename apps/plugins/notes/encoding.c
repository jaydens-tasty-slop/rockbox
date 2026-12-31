/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "encoding.h"
#include "lib/ui/ui_utf8.h"

/* The most a byte of an old code page grows to */
#define MOST_GROWTH 3
/* Converted at a time. A character of two bytes is never cut: a piece ends
 * after an ASCII character, or else the text does. */
#define PIECE 256

enum encoding encoding_of(const char *text, int size)
{
    int good = 0, bad = 0, step;

    if (size >= 2 && (!rb->memcmp(text, "\xff\xfe", 2) ||
                      !rb->memcmp(text, "\xfe\xff", 2)))
        return ENCODING_NOT_TEXT;
    for (int i = 0; i < size; i += MAX(step, 1)) {
        if (text[i] == '\0')
            return ENCODING_NOT_TEXT;
        step = ui_utf8_size(text + i, size - i);
        good += step > 1;
        bad += step == 0;
    }
    /* a few damaged characters don't make it another encoding */
    return bad > good ? ENCODING_OLD : ENCODING_UTF8;
}

static int piece_length(const char *text, int left)
{
    int length = MIN(left, PIECE);

    if (length == left)
        return left;
    for (int i = length; i > 0; i--)
        if ((unsigned char)text[i - 1] < 0x80 &&
            (i < 2 || (unsigned char)text[i - 2] < 0x80))
            return i;
    return length & ~1;
}

int encoding_to_utf8(char *memory, int capacity, int size, int codepage)
{
    char *from = memory + capacity - size, *to = memory;
    int left = size;

    memmove(from, memory, size);
    while (left > 0) {
        int length = piece_length(from, left);
        if (to + length * MOST_GROWTH > from)
            return -1;
        to = (char *)rb->iso_decode((unsigned char *)from,
                                    (unsigned char *)to, codepage, length);
        from += length;
        left -= length;
    }
    return to - memory;
}
