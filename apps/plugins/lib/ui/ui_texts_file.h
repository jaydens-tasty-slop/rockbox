/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Reading an app's texts from a language's file */
#ifndef PLUGIN_UI_TEXTS_FILE_H
#define PLUGIN_UI_TEXTS_FILE_H

#include "ui_texts_part.h"

struct ui_texts_memory {
    char *start;                        /* aligned for a uint32_t */
    size_t size;
};

/* The translation of `english`, now at the end of the memory, which is that
 * much smaller. NULL: the file has none, or it can't be used. */
const struct ui_texts_part *
ui_texts_read(int file, const struct ui_text_table *english,
              struct ui_texts_memory *memory);

#endif
