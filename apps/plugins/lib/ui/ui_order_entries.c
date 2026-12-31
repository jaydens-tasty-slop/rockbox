/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ui_internal.h"

/* The core draws the entries: those with words of both directions, put in the
 * order that this takes */
void ui_order_entries(const char **ordered, const char *const *strings,
                      int count)
{
    size_t size, used = 0;
    char *copies = ui_scratch(&size);           /* nothing draws meanwhile */

    memcpy(ordered, strings, count * sizeof(ordered[0]));
    for (int i = 0; ui_order_line && i < count; i++) {
        const char *line = ui_order_line(strings[i]);
        size_t length = rb->strlen(line) + 1;

        if (line == strings[i] || used + length > size)
            continue;
        ordered[i] = memcpy(copies + used, line, length);
        used += length;
    }
}
