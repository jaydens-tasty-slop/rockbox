/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A note as a list of lines, each in memory of its own: slow, simple, and
 * written apart from document.c, to compare that with. */
#ifndef TEST_MODEL_H
#define TEST_MODEL_H

#include "../document.h"

#define MODEL_LINES 400

struct model_line {
    char words[200];            /* the whole line, but for its end */
    char end[3];
};

struct model {
    struct model_line lines[MODEL_LINES];
    int count;
    bool has_bom, is_shopper;
    char line_end[3];           /* for new lines */
};

void model_read(struct model *model, const char *text, int size,
                bool is_shopper);
int model_write(const struct model *model, char *text);
/* Which line starts at that offset; `count` for the text's end */
int model_line_at(const struct model *model, int offset);

bool model_is_item(const struct model *model, int line);
bool model_is_ticked(const struct model *model, int line);
int model_block_end(const struct model *model, int line);

void model_set_ticked(struct model *model, int line, bool ticked);
int model_remove_ticked(struct model *model);
void model_remove(struct model *model, int line);
void model_insert(struct model *model, int before, const char *words);
/* Returns where the block is then */
int model_move(struct model *model, int line, int to);

#endif
