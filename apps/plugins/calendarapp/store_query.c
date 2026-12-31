/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What is on which day, and what an event says. */
#include "store_parts.h"

int store_source_count(void)
{
    return source_count;
}

const struct source *store_source(int source)
{
    return &sources[source];
}

int store_event_count(void)
{
    return event_count;
}

/* ---- when events happen ---- */

static bool is_exception(int number, int day)
{
    for (const struct note *note = notes; note < notes_end; note++)
        if (note->event == number && note->day == day)
            return true;
    return false;
}

/* The next day the event begins on */
static int next_start(int number, int from, int limit)
{
    const struct event *event = &events[number];
    int day = from;

    if (event->last_day != NEVER_ENDS)
        limit = MIN(limit, (int)(event->last_day - event->extra_days));
    for (;;) {
        day = repeat_next(&rules[event->rule], event->first_day, day, limit);
        if (day == NO_DAY || !event->has_exceptions ||
            !is_exception(number, day))
            return day;
        day++;
    }
}

/* The first day from `from` to `limit` that the event is on */
static int next_day(int number, int from, int limit)
{
    const struct event *event = &events[number];
    int day;

    if (from > limit || (int)event->last_day < from ||
        event->first_day > limit)
        return NO_DAY;
    if (!event->rule)
        return MAX(event->first_day, from);
    day = next_start(number, from - event->extra_days, limit);
    return day == NO_DAY ? NO_DAY : MAX(day, from);
}

/* By day, then what has no time, then by time */
static int order_of(const struct occurrence *occurrence)
{
    return occurrence->day * (MINUTES_PER_DAY + 1) +
           event_minute(occurrence->event) + 1;
}

/* Into the ordered list; what no longer fits drops out at its end */
static int insert(struct occurrence *list, int count, int most,
                  struct occurrence occurrence)
{
    int place = count, order = order_of(&occurrence);

    while (place > 0 && order_of(&list[place - 1]) > order)
        place--;
    if (place == most)
        return count;
    count = MIN(count + 1, most);
    memmove(&list[place + 1], &list[place],
            (count - place - 1) * sizeof(list[0]));
    list[place] = occurrence;
    return count;
}

int store_collect(int from, int to, struct occurrence *list, int most)
{
    int count = 0;

    from = MAX(from, FIRST_DAY);
    to = MIN(to, LAST_DAY);
    for (int i = 0; i < event_count; i++) {
        int day = next_day(i, from, to);

        while (day != NO_DAY) {
            count = insert(list, count, most, (struct occurrence){ day, i });
            if (count == most)          /* later ones would drop out */
                to = MIN(to, list[most - 1].day);
            day = next_day(i, day + 1, to);
        }
    }
    return count;
}

void store_mark_days(int from, int count, uint8_t *marks)
{
    int to = from + count - 1;

    memset(marks, 0, count);
    for (int i = 0; i < event_count; i++) {
        int mark = 1 << MIN(events[i].source, 7);
        int day = next_day(i, MAX(from, FIRST_DAY), MIN(to, LAST_DAY));

        while (day != NO_DAY) {
            marks[day - from] |= mark;
            day = next_day(i, day + 1, MIN(to, LAST_DAY));
        }
    }
}

int event_source(int event)
{
    return events[event].source;
}

int event_minute(int event)
{
    int minute = events[event].minute;

    return minute == MINUTE_ALL_DAY ? ALL_DAY : minute;
}

bool event_is_own(int event)
{
    return events[event].source < SOURCE_IMPORTS;
}

/* ---- texts ---- */

const struct item *store_read(int event)
{
    if (store_is_loading() || event < 0 || event >= event_count ||
        !read_item_at(events[event].source, events[event].offset))
        return NULL;
    return &reader.item;
}
