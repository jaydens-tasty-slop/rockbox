/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "item.h"
#include "lib/ui/ui_utf8.h"

void item_clear(struct item *item)
{
    memset(item, 0, sizeof(*item));
    item->start = item->end = (struct moment){ NO_DAY, ALL_DAY };
    item->last_start = item->replaces_day = NO_DAY;
}

bool copy_text(char *to, int size, const char *from, int length)
{
    bool fits = length < size;

    if (!fits)
        length = ui_utf8_cut(from, size - 1);
    for (int i = 0; i < length; i++)
        to[i] = (unsigned char)from[i] < ' ' ? ' ' : from[i];
    to[length] = '\0';
    return fits;
}

int read_digits(const char *text, int count)
{
    int number = 0;

    for (int i = 0; i < count; i++) {
        if (text[i] < '0' || text[i] > '9')
            return -1;
        number = number * 10 + text[i] - '0';
    }
    return number;
}
