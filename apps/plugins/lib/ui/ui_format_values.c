/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Values in the places a translation gives them */
#include "ui_texts.h"
#include "ui_utf8.h"

struct output {
    char *text;
    size_t used, size;
};

/* Returns its length. Where the output is full, no part of it is added, and
 * nothing after it. */
static size_t add_character(struct output *output, const char *text)
{
    size_t length = 1;

    while (ui_utf8_is_inside(text + length))
        length++;
    if (output->used + length >= output->size) {
        output->size = 0;
        return length;
    }
    for (size_t i = 0; i < length; i++)
        output->text[output->used++] = text[i];
    return length;
}

/* "{1}" is 0; -1: not a place for one of `count` values */
static int value_at(const char *text, int count)
{
    int value = text[0] == '{' ? text[1] - '1' : -1;

    return value >= 0 && value < count && text[2] == '}' ? value : -1;
}

void ui_format_values(char *out, size_t size, const char *format,
                      const char *const *values, int count)
{
    struct output output = { out, 0, size };

    while (*format) {
        int value = value_at(format, count);

        if (value < 0) {
            format += add_character(&output, format);
            continue;
        }
        for (const char *text = values[value]; *text; )
            text += add_character(&output, text);
        format += 3;
    }
    out[output.used] = '\0';
}
