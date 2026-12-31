/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "words.h"
#include "lib/ui/ui_utf8.h"

#define LONGEST_CHARACTER 4     /* bytes in UTF-8 */

static bool is_utf8(const char *raw, size_t length)
{
    while (length > 0 && *raw) {
        int bytes = ui_utf8_size(raw, length);

        if (!bytes)
            return false;
        raw += bytes;
        length -= bytes;
    }
    return true;
}

/* A line may end in "\r", "\n" or both */
static char control_character(const char *raw, size_t at, bool lines)
{
    if (!lines || (raw[at] != '\r' && raw[at] != '\n'))
        return ' ';
    return raw[at] == '\n' && at > 0 && raw[at - 1] == '\r' ? '\0' : '\n';
}

void clean_text(char *clean, size_t size, const char *raw, size_t length,
                bool lines)
{
    bool utf8 = is_utf8(raw, length);
    char *end = clean, *limit = clean + size - LONGEST_CHARACTER - 1;

    for (size_t i = 0; i < length && raw[i] && end < limit; i++) {
        unsigned char character = raw[i];

        if (character < ' ') {
            char control = control_character(raw, i, lines);

            if (control)
                *end++ = control;
        } else if (character < 0x7f || utf8)
            *end++ = character;
        else
            end = (char *)rb->utf8encode(character, (unsigned char *)end);
    }
    while (end > clean && (end[-1] == ' ' || end[-1] == '\n'))
        end--;
    *end = '\0';
}

char *find_character(char *text, char character)
{
    while (*text && *text != character)
        text++;
    return *text ? text : NULL;
}

bool add_text(char *text, size_t size, const char *format, ...)
{
    size_t used = rb->strlen(text);
    va_list arguments;
    int length;

    if (used + 1 >= size)
        return false;
    va_start(arguments, format);
    length = rb->vsnprintf(text + used, size - used, format, arguments);
    va_end(arguments);
    return length >= 0 && (size_t)length < size - used;
}

bool add_count(char *text, size_t size, int plural, int number)
{
    return add_text(text, size, ui_plural(plural, number), number);
}

bool add_counts(char *text, size_t size, ui_text_id both,
                int first, int first_number, int second, int second_number)
{
    char counts[2][48], line[128];

    rb->snprintf(counts[0], sizeof(counts[0]), ui_plural(first, first_number),
                 first_number);
    rb->snprintf(counts[1], sizeof(counts[1]), ui_plural(second, second_number),
                 second_number);
    ui_format(line, sizeof(line), ui_tr(both), counts[0], counts[1]);
    return add_text(text, size, "%s", line);
}
