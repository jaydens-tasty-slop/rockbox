/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Reading all files, a little at a time. */
#include "store_parts.h"
#include "card.h"

uint32_t calendar_end;

static bool is_loading;
static int skipped_files;
static int loading_source;
static uint32_t loaded_bytes, source_size;

static bool is_calendar_name(const char *name)
{
    int length = rb->strlen(name);

    return name[0] != '.' && length > 4 &&
           !rb->strcasecmp(name + length - 4, ".ics");
}

static void add_import(const char *name)
{
    struct source *source = &sources[source_count];

    if (source_count == MAX_SOURCES ||
        rb->strlen(name) >= sizeof(source->file_name)) {
        skipped_files++;
        return;
    }
    rb->strlcpy(source->file_name, name, sizeof(source->file_name));
    /* until the file says a better one, its name without ".ics" */
    copy_text(source->label, sizeof(source->label), name,
              rb->strlen(name) - 4);
    source_count++;
}

static void find_imports(void)
{
    DIR *directory = rb->opendir(IMPORT_DIR);
    struct dirent *entry;

    if (!directory)
        return;
    while ((entry = rb->readdir(directory)))
        if (is_calendar_name((const char *)entry->d_name))
            add_import((const char *)entry->d_name);
    rb->closedir(directory);
}

/* Go on to the file; false: there are no more */
static bool begin_source(int source)
{
    loading_source = source;
    loaded_bytes = source_size = 0;
    if (source == source_count)
        return false;
    start_reader(source, 0);
    if (source < SOURCE_IMPORTS) {
        enum ui_file_recovery recovery =
            ui_file_try_recover(source_path(source));

        sources[source].has_card_fault = recovery != UI_FILE_WHOLE;
        sources[source].is_unreadable = recovery == UI_FILE_INCOMPLETE;
        if (sources[source].is_unreadable)
            return true;
    }
    if (!open_at(source, 0)) {
        /* the user's own files need not be there */
        sources[source].is_unreadable = source >= SOURCE_IMPORTS ||
                                        !ui_file_is_missing(source_path(source));
        return true;
    }
    source_size = rb->ffilesize(open_file);
    if (source_size >= LARGEST_FILE) {
        sources[source].is_unreadable = true;
        store_close();
    }
    return true;
}

static void end_source(void)
{
    int source = loading_source;

    if (finish_reader(source))
        list_event(&reader.item, source);
    if (source == SOURCE_EVENTS)
        calendar_end = reader.ics.calendar_end;
    if (source >= SOURCE_IMPORTS && reader.ics.calendar_name[0])
        rb->strlcpy(sources[source].label, reader.ics.calendar_name,
                    sizeof(sources[source].label));
    settle_notes();
    store_close();
}

void store_start_loading(const struct zone *zone)
{
    store_close();
    set_reader_zone(zone);
    table_clear();
    calendar_end = 0;
    skipped_files = 0;
    find_imports();
    is_loading = begin_source(0);
}

/* One buffer of the file; false: it was the last */
static bool load_part(void)
{
    int size = open_file >= 0 ? rb->read(open_file, copy_buffer, COPY_SIZE)
                              : 0;
    int start = 0, used;

    if (size < 0)
        sources[loading_source].is_unreadable = true;
    while (start < size) {
        if (feed_reader(loading_source, copy_buffer + start, size - start,
                        &used))
            list_event(&reader.item, loading_source);
        start += used;
    }
    loaded_bytes += MAX(size, 0);
    return size > 0;
}

bool store_load(int ticks)
{
    long end = *rb->current_tick + ticks;

    while (is_loading && TIME_BEFORE(*rb->current_tick, end)) {
        if (load_part())
            continue;
        end_source();
        is_loading = begin_source(loading_source + 1);
    }
    return is_loading;
}

bool store_is_loading(void)
{
    return is_loading;
}

int store_load_permille(void)
{
    int done = loading_source * 1000;

    if (source_size)                    /* in KiB: no overflow */
        done += (loaded_bytes >> 10) * 1000 / ((source_size >> 10) + 1);
    return done / MAX(source_count, 1);
}

int store_skipped_files(void)
{
    return skipped_files;
}
