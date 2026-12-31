/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Reading an event from its file. */
#include "store_parts.h"
#include "card.h"

int open_file = -1;
static int open_source;
static struct zone zone;

union reader reader;
_Static_assert(offsetof(struct memo_reader, item) == 0 &&
               offsetof(struct ics_reader, item) == 0, "reader.item");

const char *source_path(int source)
{
    static char path[sizeof(IMPORT_DIR) + sizeof(sources[0].file_name)];

    if (source == SOURCE_MEMOS)
        return MEMO_FILE;
    if (source == SOURCE_EVENTS)
        return EVENTS_FILE;
    rb->snprintf(path, sizeof(path), IMPORT_DIR "/%s",
                 sources[source].file_name);
    return path;
}

void store_close(void)
{
    if (open_file >= 0)
        rb->close(open_file);
    open_file = -1;
}

bool open_at(int source, uint32_t offset)
{
    if (open_file < 0 || open_source != source) {
        store_close();
        open_file = rb->open(source_path(source), O_RDONLY);
        open_source = source;
    }
    return open_file >= 0 &&
           rb->lseek(open_file, offset, SEEK_SET) == (off_t)offset;
}

void set_reader_zone(const struct zone *new_zone)
{
    zone = *new_zone;
}

void start_reader(int source, uint32_t offset)
{
    if (source == SOURCE_MEMOS)
        memo_start(&reader.memo, offset);
    else
        ics_start(&reader.ics, &zone, offset);
}

bool feed_reader(int source, const char *data, int size, int *used)
{
    if (source == SOURCE_MEMOS)
        return memo_read(&reader.memo, data, size, used);
    return ics_read(&reader.ics, data, size, used);
}

bool finish_reader(int source)
{
    return source == SOURCE_MEMOS ? memo_finish(&reader.memo)
                                  : ics_finish(&reader.ics);
}

/* Read on to the end of an event; false: there is none */
static bool read_one_item(int source)
{
    int size, used;

    while ((size = rb->read(open_file, copy_buffer, COPY_SIZE)) > 0)
        if (feed_reader(source, copy_buffer, size, &used))
            return true;
    return size == 0 && finish_reader(source);
}

bool read_item_at(int source, uint32_t offset)
{
    struct item *item = &reader.item;

    if (!open_at(source, offset))
        return false;
    start_reader(source, offset);
    if (!read_one_item(source) || item->start.day == NO_DAY)
        return false;
    /* the user's own count, as they do in the memos */
    if (source == SOURCE_EVENTS)
        item->counts_years = item->repeat.frequency == YEARLY &&
                             !item->year_is_unknown;
    return true;
}
