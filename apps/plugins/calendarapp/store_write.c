/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Changing the user's events: in the files, and in the table as loading
 * would have them. */
#include "store_parts.h"
#include "card.h"

/* A file has changed from `offset` on: what is behind it moves */
static void shift_offsets(int source, uint32_t offset, int distance)
{
    for (int i = 0; i < event_count; i++)
        if (events[i].source == (unsigned)source && events[i].offset >= offset)
            events[i].offset += distance;
    if (source == SOURCE_EVENTS && calendar_end >= offset && calendar_end)
        calendar_end += distance;
}

/* Bytes for an event in a file, and where in them the event begins */
static struct file_text {
    char text[sizeof(ICS_HEAD) + ICS_EVENT_SIZE + sizeof(ICS_TAIL) + 2];
    int length, start;
} file_text;

static void begin_text(void)
{
    memset(&file_text, 0, sizeof(file_text));
}

static void append(const char *text)
{
    file_text.length = rb->strlcat(file_text.text, text,
                                   sizeof(file_text.text));
}

static struct moment time_for_files(const struct item *item)
{
    const struct tm *now = rb->get_time();
    struct date date = { now->tm_year + 1900, now->tm_mon + 1, now->tm_mday };

    if (!date_is_valid(date))
        return (struct moment){ item->start.day, 0 };
    return (struct moment){ day_from_date(date),
                            now->tm_hour * 60 + now->tm_min };
}

static void append_event(int source, const struct item *item)
{
    char *text = file_text.text + file_text.length;     /* there is room */

    file_text.start = file_text.length;
    if (source == SOURCE_MEMOS)
        file_text.length += memo_write(text, item);
    else
        file_text.length += ics_write(
            text, item, *rb->current_tick ^ (uint32_t)rb->rand() << 8,
            time_for_files(item));
}

/* file_text in the place of `size` bytes at `offset` */
static enum ui_file_result replace_in_file(int source, uint32_t offset,
                                           uint32_t size)
{
    enum ui_file_result result;

    store_close();
    if (sources[source].is_unreadable)  /* who knows what is where in it? */
        return UI_FILE_HALF_SAVED;
    if (sources[source].has_card_fault)
        return UI_FILE_NOT_SAVED;
    result = card_replace(source_path(source), offset, size, file_text.text,
                          file_text.length);
    if (result == UI_FILE_SAVED)
        shift_offsets(source, offset + size, file_text.length - (int)size);
    return result;
}

/* The event that was just written, as loading would have it. *number: its
 * own, or -1 if it isn't in the list. false: it can't be read, and so the
 * list isn't what is in the file. */
static bool add_written(int source, uint32_t offset, int *number)
{
    if (!read_item_at(source, offset)) {
        sources[source].is_unreadable = true;
        return false;
    }
    *number = list_event(&reader.item, source);
    settle_notes();
    return true;
}

static int home_of(const struct item *item)
{
    return memo_can_hold(item) ? SOURCE_MEMOS : SOURCE_EVENTS;
}

/* *number: as add_written() gives it */
static enum ui_file_result add_to_file(const struct item *item, int *number)
{
    int source = home_of(item);
    enum ui_file_result result;
    char last_byte = '\n';
    uint32_t place;

    place = card_file_size(source_path(source), &last_byte);
    begin_text();

    bool in_calendar = source == SOURCE_EVENTS && calendar_end;
    bool new_calendar = source == SOURCE_EVENTS && !calendar_end;
    if (in_calendar)
        place = calendar_end;
    else if (last_byte != '\n')
        append("\n");
    if (new_calendar)
        append(ICS_HEAD);
    append_event(source, item);
    int end = file_text.length;
    if (new_calendar)
        append(ICS_TAIL);

    result = replace_in_file(source, place, 0);
    if (result != UI_FILE_SAVED)
        return result;
    if (new_calendar)
        calendar_end = place + end;
    return add_written(source, place + file_text.start, number)
           ? UI_FILE_SAVED : UI_FILE_HALF_SAVED;
}

enum ui_file_result store_add(const struct item *item)
{
    int number;

    return add_to_file(item, &number);
}

enum ui_file_result store_delete(int event)
{
    int source = event_source(event);
    uint32_t offset = events[event].offset;
    enum ui_file_result result;

    if (!store_read(event))
        return UI_FILE_NOT_SAVED;
    begin_text();
    result = replace_in_file(source, offset, reader.item.size);
    if (result == UI_FILE_SAVED)
        unlist_event(event);
    return result;
}

/* In the same file: one change, so that it can't be there twice or not at
 * all */
static enum ui_file_result change_in_place(int event,
                                           const struct item *item)
{
    int source = event_source(event);
    uint32_t offset = events[event].offset;
    enum ui_file_result result;
    int number;

    if (!store_read(event))
        return UI_FILE_NOT_SAVED;
    begin_text();
    append_event(source, item);
    result = replace_in_file(source, offset, reader.item.size);
    if (result != UI_FILE_SAVED)
        return result;
    unlist_event(event);
    return add_written(source, offset, &number) ? UI_FILE_SAVED
                                                : UI_FILE_HALF_SAVED;
}

/* To the other file: better twice than lost */
static enum ui_file_result move_and_change(int event, const struct item *item)
{
    enum ui_file_result result;
    int added;

    result = add_to_file(item, &added);
    if (result != UI_FILE_SAVED)
        return result;
    result = store_delete(event);
    /* half deleted it will be gone, and the new one has to stay */
    if (result == UI_FILE_NOT_SAVED && added >= 0 &&
        store_delete(added) == UI_FILE_HALF_SAVED)
        return UI_FILE_HALF_SAVED;
    return result;
}

enum ui_file_result store_change(int event, const struct item *item)
{
    return event_source(event) == home_of(item)
           ? change_in_place(event, item) : move_and_change(event, item);
}
