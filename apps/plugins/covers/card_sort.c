/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "card_sort.h"

static int compare(const void *a, const void *b)
{
    const struct sort_record *first = a, *second = b;

    for (int i = 0; i < 3; i++)
        if (first->key[i] != second->key[i])
            return first->key[i] < second->key[i] ? -1 : 1;
    return 0;
}

void sort_begin(struct card_sort *sort, void *memory, size_t size,
                const char *path)
{
    rb->memset(sort, 0, sizeof(*sort));
    sort->memory = memory;
    sort->capacity = size / sizeof(sort->memory[0]);
    sort->path = path;
    sort->file = -1;
}

static void sort_memory(struct card_sort *sort)
{
    rb->qsort(sort->memory, sort->filled, sizeof(sort->memory[0]), compare);
}

/* ---- adding ---- */

static void write_run(struct card_sort *sort)
{
    int bytes = sort->filled * sizeof(sort->memory[0]);

    if (sort->file < 0)
        sort->file = rb->open(sort->path, O_RDWR | O_CREAT | O_TRUNC, 0666);
    if (sort->file < 0 || sort->run_count == SORT_MAX_RUNS) {
        sort->failed = true;
        return;
    }
    sort_memory(sort);
    if (rb->write(sort->file, sort->memory, bytes) != bytes)
        sort->failed = true;
    sort->runs[sort->run_count++] = (struct sort_run){
        .next = sort->written, .left = sort->filled,
    };
    sort->written += sort->filled;
    sort->filled = 0;
}

void sort_add(struct card_sort *sort, const struct sort_record *record)
{
    if (sort->filled == sort->capacity)
        write_run(sort);
    if (!sort->failed)
        sort->memory[sort->filled++] = *record;
}

/* ---- reading ---- */

/* Everything fitted: it is one run that is in its buffer already */
static void begin_reading_memory(struct card_sort *sort)
{
    sort_memory(sort);
    sort->run_count = 1;
    sort->runs[0] = (struct sort_run){
        .buffer = sort->memory, .filled = sort->filled,
    };
}

static void begin_reading(struct card_sort *sort)
{
    sort->reading = true;
    if (sort->run_count == 0) {
        begin_reading_memory(sort);
        return;
    }
    if (sort->filled > 0)
        write_run(sort);
    sort->capacity /= sort->run_count;
    for (int i = 0; i < sort->run_count; i++)
        sort->runs[i].buffer = sort->memory + i * sort->capacity;
}

static bool refill(struct card_sort *sort, struct sort_run *run)
{
    int count = MIN(run->left, sort->capacity);
    int bytes = count * sizeof(run->buffer[0]);

    if (count == 0)
        return false;
    rb->lseek(sort->file, run->next * sizeof(run->buffer[0]), SEEK_SET);
    if (rb->read(sort->file, run->buffer, bytes) != bytes) {
        sort->failed = true;
        return false;
    }
    run->next += count;
    run->left -= count;
    run->position = 0;
    run->filled = count;
    return true;
}

static bool has_more(struct card_sort *sort, struct sort_run *run)
{
    return run->position < run->filled || refill(sort, run);
}

bool sort_next(struct card_sort *sort, struct sort_record *record)
{
    struct sort_run *best = NULL;

    if (!sort->reading)
        begin_reading(sort);
    for (int i = 0; i < sort->run_count; i++) {
        struct sort_run *run = &sort->runs[i];

        if (has_more(sort, run) &&
            (!best || compare(&run->buffer[run->position],
                              &best->buffer[best->position]) < 0))
            best = run;
    }
    if (!best || sort->failed)
        return false;
    *record = best->buffer[best->position++];
    return true;
}

void sort_end(struct card_sort *sort)
{
    if (sort->file < 0)
        return;
    rb->close(sort->file);
    rb->remove(sort->path);
    sort->file = -1;
}
