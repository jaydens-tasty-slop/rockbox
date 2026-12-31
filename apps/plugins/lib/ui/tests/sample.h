/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A language's file of the texts in sample/lang, to be damaged and read */
#ifndef SAMPLE_H
#define SAMPLE_H

#include <stdbool.h>
#include <stddef.h>
#include "ui_texts_file.h"
#include "plugintexts/sample.h"

extern const struct ui_text_table sample_texts;

struct sample_file {
    unsigned char bytes[4096];
    size_t size;
};

/* As the tool made it */
struct sample_file sample_load(void);
/* The one part of it */
struct ui_texts_part *sample_part(struct sample_file *file);
/* After a change to the part, so that not only the checksum is wrong */
void sample_seal(struct sample_file *file);

/* The file read as the player does it, with `memory_size` bytes for texts.
 * What it returns stays until the next call. */
const struct ui_texts_part *sample_read(const struct sample_file *file,
                                        size_t memory_size);
/* Reads every text as the player would; true: all are inside the part */
bool sample_texts_are_inside(const struct ui_texts_part *part);

/* The index of an id: its place in a part */
static inline int sample_index(int id)
{
    return id - UI_FIRST_APP_TEXT;
}

#endif
