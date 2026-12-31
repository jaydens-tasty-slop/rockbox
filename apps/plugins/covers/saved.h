/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the app remembers: the order and the place in it. */
#ifndef COVERS_SAVED_H
#define COVERS_SAVED_H

#include "album_list.h"

struct saved {
    uint32_t version;
    int32_t order;              /* enum album_order */
    int32_t opens_in_grid;
    struct album_key album;     /* the last one in front */
};
extern struct saved saved;

void saved_load(void);
void saved_store(void);         /* if it changed */

#endif
