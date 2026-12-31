/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A language's texts of one app, as they are in a file on the card and then in
 * memory. tools/plugin_texts.pl writes the file, langs/deutsch.apps:
 *
 *     struct ui_texts_file_header
 *     struct ui_texts_place       for each app
 *     struct ui_texts_part        for each app
 *
 * The card can hold any file, so nothing in it is believed before
 * ui_texts_part_is_good(). */
#ifndef PLUGIN_UI_TEXTS_PART_H
#define PLUGIN_UI_TEXTS_PART_H

#include "ui_texts.h"

#define UI_TEXTS_MAGIC      "RBAT"
#define UI_TEXTS_VERSION    1
#define UI_TEXTS_MOST_APPS  500
#define UI_TEXTS_NO_TEXT    0xffff      /* an offset: English has to do */

struct ui_texts_file_header {
    char magic[4];
    uint16_t version;
    uint16_t apps;
};

struct ui_texts_place {
    uint32_t key;                       /* struct ui_text_table's */
    uint32_t offset, size;              /* of the part, in the file */
};

struct ui_texts_part {
    uint32_t key;
    uint32_t checksum;                  /* of all that follows */
    uint32_t text_bytes;
    uint16_t count;
    uint8_t plural_rule;                /* enum plural_rule */
    uint8_t from_right;                 /* how the language is read */
    uint16_t offsets[];                 /* from the first text; `count`, and
                                         * then the texts, each with a NUL */
};

/* The checksum is of the part's bytes from here on */
#define UI_TEXTS_CHECKED_FROM offsetof(struct ui_texts_part, text_bytes)

static inline const char *ui_texts_part_texts(const struct ui_texts_part *part)
{
    return (const char *)&part->offsets[part->count];
}

/* Text number `index`, or NULL: it isn't translated */
const char *ui_texts_part_text(const struct ui_texts_part *part, int index);
static inline const char *ui_english_text(const struct ui_text_table *table,
                                          int index)
{
    return table->english + table->offsets[index];
}

/* Can these `size` bytes be used as a translation of `table`? `checksum` was
 * worked out from them. */
bool ui_texts_part_is_good(const struct ui_texts_part *part, size_t size,
                           uint32_t checksum,
                           const struct ui_text_table *table);

#endif
