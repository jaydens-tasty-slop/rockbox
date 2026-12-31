/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ui_utf8.h"

unsigned ui_utf8_at(const char *text)
{
    unsigned letter = (unsigned char)*text;

    if (letter >= 0xc0)
        letter &= letter >= 0xe0 ? 0x0f : 0x1f;
    while (ui_utf8_is_inside(++text))
        letter = letter << 6 | (*text & 0x3f);
    return letter;
}

int ui_utf8_size(const char *text, int left)
{
    unsigned char first = left > 0 ? *text : 0xff;
    int size = first < 0x80 ? 1 : first < 0xc2 ? 0 : first < 0xe0 ? 2
             : first < 0xf0 ? 3 : first < 0xf5 ? 4 : 0;

    if (size > left)
        return 0;
    for (int i = 1; i < size; i++)
        if (!ui_utf8_is_inside(text + i))
            return 0;
    return size;
}

size_t ui_utf8_cut(const char *text, size_t length)
{
    while (length > 0 && ui_utf8_is_inside(text + length))
        length--;
    return length;
}

bool ui_utf8_copy(char *to, const char *from, size_t size)
{
    size_t length = 0;

    while (length < size && from[length]) {
        to[length] = from[length];
        length++;
    }
    if (length < size) {
        to[length] = '\0';
        return true;
    }
    to[ui_utf8_cut(from, size - 1)] = '\0';
    return false;
}

bool ui_is_blank(const char *text)
{
    while (*text == ' ')
        text++;
    return !*text;
}
