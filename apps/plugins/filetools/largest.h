/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The largest things seen so far, largest first, in a fixed piece of memory.
 * The names share it; when it is full the smallest goes. */
#ifndef FILETOOLS_LARGEST_H
#define FILETOOLS_LARGEST_H

#include "file_kind.h"

#define LARGEST_COUNT      10
#define LARGEST_NAMES_SIZE 560          /* two names of 255 bytes and some */

struct largest {
    int count, names_used;
    struct largest_item {
        uint64_t bytes;
        short name;                     /* where in `names` */
        uint8_t kind;                   /* enum file_kind */
    } items[LARGEST_COUNT];
    char names[LARGEST_NAMES_SIZE];
};

void largest_add(struct largest *largest, const char *name,
                 enum file_kind kind, uint64_t bytes);
const char *largest_name(const struct largest *largest, int index);

#endif
