/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ui_texts_part.h"
#include "ui_plural.h"
#include <string.h>

const char *ui_texts_part_text(const struct ui_texts_part *part, int index)
{
    uint16_t offset = part->offsets[index];

    return offset == UI_TEXTS_NO_TEXT ? NULL
                                      : ui_texts_part_texts(part) + offset;
}

/* ---- printf's conversions ---- */

static bool is_letter(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

/* What may stand between a % and the letter that ends the conversion */
static bool is_in_conversion(char c)
{
    return (c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.' ||
           c == '*' || c == 'h' || c == 'l' || c == 'z';
}

/* The length of the conversion that `text` begins with, "%d" or "%%", or 0:
 * the % is just a sign, as in "10% of it" */
static int conversion_length(const char *text)
{
    int length = 1;

    while (is_in_conversion(text[length]))
        length++;
    return is_letter(text[length]) || text[length] == '%' ? length + 1 : 0;
}

/* The next %, or the end */
static const char *find_percent(const char *text)
{
    while (*text && *text != '%')
        text++;
    return text;
}

/* The next conversion, or the end */
static const char *find_conversion(const char *text)
{
    text = find_percent(text);
    while (*text && !conversion_length(text))
        text = find_percent(text + 1);
    return text;
}

/* A translation is given to printf where the English is, with the same values:
 * another conversion would make it read what isn't there. A text without any
 * in English never gets to printf. */
static bool has_same_conversions(const char *english, const char *text)
{
    english = find_conversion(english);
    if (!*english)
        return true;
    while (*english) {
        int length = conversion_length(english);

        text = find_percent(text);
        if (!*text || conversion_length(text) != length ||
            memcmp(text, english, length))
            return false;
        text += length;
        english = find_conversion(english + length);
    }
    return !*find_percent(text);
}

/* ---- the whole part ---- */

static bool has_right_size(const struct ui_texts_part *part, size_t size)
{
    const size_t most = UI_TEXTS_NO_TEXT;

    return size > sizeof(*part) && part->text_bytes > 0 &&
           part->text_bytes <= most &&
           size == sizeof(*part) + part->count * sizeof(part->offsets[0]) +
                   part->text_bytes;
}

/* With a NUL at the very end, a text that starts inside ends inside */
static bool ends_in_nul(const struct ui_texts_part *part)
{
    return ui_texts_part_texts(part)[part->text_bytes - 1] == '\0';
}

static bool is_text_good(const struct ui_texts_part *part, int index,
                         const struct ui_text_table *table)
{
    uint16_t offset = part->offsets[index];

    if (offset == UI_TEXTS_NO_TEXT)
        return true;
    return offset < part->text_bytes &&
           has_same_conversions(ui_english_text(table, index),
                                ui_texts_part_text(part, index));
}

bool ui_texts_part_is_good(const struct ui_texts_part *part, size_t size,
                           uint32_t checksum,
                           const struct ui_text_table *table)
{
    if (!has_right_size(part, size) || part->checksum != checksum ||
        part->key != table->key || part->count != table->count ||
        part->plural_rule >= PLURAL_RULES || !ends_in_nul(part))
        return false;
    for (int i = 0; i < part->count; i++)
        if (!is_text_good(part, i, table))
            return false;
    return true;
}
