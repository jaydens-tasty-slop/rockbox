/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Sorting any number of records in little memory: as many as fit are sorted
 * at a time and written to the card, and then these runs are read back side
 * by side.
 *
 *     sort_begin(&sort, memory, size, "/file");
 *     while (...) sort_add(&sort, &record);
 *     while (sort_next(&sort, &record)) ...
 *     sort_end(&sort);
 */
#ifndef COVERS_CARD_SORT_H
#define COVERS_CARD_SORT_H

#include "plugin.h"

/* In the order of key[0], then key[1], then key[2] */
struct sort_record { int32_t key[3], data[3]; };

#define SORT_MAX_RUNS 64

struct sort_run {
    int32_t next, left;         /* on the card: the next one's number */
    struct sort_record *buffer;
    int position, filled;       /* in the buffer */
};

struct card_sort {
    struct sort_record *memory;
    int capacity;               /* records that fit */
    int filled;
    int32_t written;
    const char *path;
    int file;
    int run_count;
    bool reading;
    bool failed;                /* the card is full or gone */
    struct sort_run runs[SORT_MAX_RUNS];
};

void sort_begin(struct card_sort *sort, void *memory, size_t size,
                const char *path);
void sort_add(struct card_sort *sort, const struct sort_record *record);
/* The next in order; false: that was the last, or it failed */
bool sort_next(struct card_sort *sort, struct sort_record *record);
void sort_end(struct card_sort *sort);

#endif
