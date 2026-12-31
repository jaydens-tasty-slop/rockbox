/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The events of all files in memory, and what belongs to them. */
#include "store_parts.h"

#define MAX_RULES  80
#define MAX_EVENTS 60000

struct event *events;
struct note *notes, *notes_end;
int event_count;
struct repeat rules[MAX_RULES];
static int rule_count;

struct source sources[MAX_SOURCES];
int source_count;

static int today;
/* Events that ended before this day had to make room; NO_DAY: none yet */
static int kept_from;

void store_open(void *memory, size_t size, int day)
{
    ALIGN_BUFFER(memory, size, sizeof(uint32_t));
    events = memory;
    notes_end = (struct note *)((char *)memory + size);
    today = day;
}

void table_clear(void)
{
    event_count = 0;
    notes = notes_end;
    rule_count = 1;                     /* the first one is "once" */
    kept_from = NO_DAY;
    memset(sources, 0, sizeof(sources));
    rb->strcpy(sources[SOURCE_MEMOS].label, "Memos");
    rb->strcpy(sources[SOURCE_EVENTS].label, "My events");
    source_count = SOURCE_IMPORTS;
}

/* ---- memory ---- */

static bool has_room(size_t size)
{
    return (char *)&events[event_count] + size <= (char *)notes;
}

static bool add_note(uint32_t uid_hash, int event, int day)
{
    if (!has_room(sizeof(*notes)))
        return false;
    *--notes = (struct note){ uid_hash, event, day };
    return true;
}

static bool is_about_event(const struct note *note)
{
    return note->event != NOTE_REPLACES;
}

static bool ended_before(const struct event *event, int day)
{
    return !event->rule && (int)event->last_day < day;
}

/* The numbers of events after those that go */
static void renumber_notes(int day)
{
    for (struct note *note = notes; note < notes_end; note++) {
        int gone = 0;

        if (!is_about_event(note))
            continue;
        for (int i = 0; i < note->event; i++)
            gone += ended_before(&events[i], day);
        note->event -= gone;
    }
}

/* Take out single events that are over; false: there were none */
static bool drop_events_before(int day)
{
    int kept = 0, before = event_count;

    renumber_notes(day);
    for (int i = 0; i < event_count; i++) {
        struct source *source = &sources[events[i].source];

        if (ended_before(&events[i], day)) {
            source->events--;
            source->left_out++;
        } else
            events[kept++] = events[i];
    }
    event_count = kept;
    kept_from = day;
    return kept < before;
}

static bool make_room(void)
{
    static const int days_ago[] = { 5 * 365, 365, 31, 0 };

    if (today == NO_DAY)
        return false;
    for (unsigned i = 0; i < ARRAYLEN(days_ago); i++) {
        int day = today - days_ago[i];
        if ((kept_from == NO_DAY || day > kept_from) &&
            drop_events_before(day))
            return true;
    }
    return false;
}

/* ---- events into the list ---- */

/* 0: once, or no room for one more rule */
static int find_rule(const struct repeat *repeat)
{
    if (repeat->frequency == ONCE)
        return 0;
    for (int i = 1; i < rule_count; i++)
        if (!memcmp(&rules[i], repeat, sizeof(*repeat)))
            return i;
    if (rule_count == MAX_RULES)
        return 0;
    rules[rule_count] = *repeat;
    return rule_count++;
}

/* How many days more than one the item lasts */
static int extra_days(const struct item *item)
{
    int days;

    if (item->end.day == NO_DAY)
        return 0;
    days = item->end.day - item->start.day;
    /* what ends at midnight isn't on the next day */
    return item->end.minute == 0 && days > 0 ? days - 1 : days;
}

static struct event event_from_item(const struct item *item, int source)
{
    int extra = extra_days(item);
    struct event event = {
        .first_day = item->start.day, .source = source,
        .minute = item->start.minute == ALL_DAY ? MINUTE_ALL_DAY
                                                : item->start.minute,
        .rule = find_rule(&item->repeat), .offset = item->offset,
        .last_day = NEVER_ENDS,
    };

    if (event.rule)
        event.extra_days = MIN(extra, MOST_EXTRA_DAYS);
    if (!event.rule)
        event.last_day = MAX(item->start.day + extra, 0);
    else if (item->last_start != NO_DAY)
        event.last_day = MAX(item->last_start + event.extra_days, 0);
    return event;
}

/* Can it be seen on any day? */
static bool is_in_range(const struct item *item)
{
    bool repeats = item->repeat.frequency != ONCE;
    int last_start = repeats ? item->last_start : item->start.day;

    if (repeats && last_start == NO_DAY)
        return true;
    return last_start >= item->start.day &&
           last_start + extra_days(item) >= FIRST_DAY;
}

/* The days a repeating event is not on */
static void add_exceptions(struct event *event, const struct item *item,
                           struct source *source)
{
    int number = event - events;
    bool all_noted = true;

    for (int i = 0; i < item->exception_count; i++) {
        int day = item->exceptions[i];
        if (day >= FIRST_DAY && day <= LAST_DAY)
            all_noted = add_note(0, number, day) && all_noted;
    }
    event->has_exceptions = item->exception_count > 0;
    if (item->uid_hash)
        all_noted = add_note(item->uid_hash, number, NOTE_REPEATS) &&
                    all_noted;
    if (!all_noted)
        source->unread_dates++;
}

static void count_problems(struct source *source, const struct item *item,
                           bool rule_fits)
{
    if ((item->problems & PROBLEM_RULE) || !rule_fits)
        source->unread_rules++;
    if (item->problems & PROBLEM_DATES)
        source->unread_dates++;
}

int list_event(const struct item *item, int source_number)
{
    struct source *source = &sources[source_number];

    if (item->start.day == NO_DAY) {
        source->unread_events++;
        return -1;
    }
    if (item->replaces_day >= FIRST_DAY && item->replaces_day <= LAST_DAY)
        add_note(item->uid_hash, NOTE_REPLACES, item->replaces_day);
    if (item->is_cancelled || !is_in_range(item))
        return -1;

    struct event event = event_from_item(item, source_number);
    bool is_too_old = kept_from != NO_DAY && ended_before(&event, kept_from);
    if (is_too_old || event_count == MAX_EVENTS ||
        (!has_room(sizeof(event)) && !make_room())) {
        source->left_out++;
        return -1;
    }
    events[event_count++] = event;
    source->events++;
    count_problems(source, item, event.rule || item->repeat.frequency == ONCE);
    if (event.rule)
        add_exceptions(&events[event_count - 1], item, source);
    return event_count - 1;
}

/* The repeating event that one changed day belongs to */
static int find_repeating(uint32_t uid_hash)
{
    for (const struct note *note = notes; note < notes_end; note++)
        if (is_about_event(note) && note->day == NOTE_REPEATS &&
            note->uid_hash == uid_hash)
            return note->event;
    return NOTE_REPLACES;
}

void settle_notes(void)
{
    struct note *kept = notes_end;

    for (struct note *note = notes; note < notes_end; note++) {
        if (is_about_event(note))
            continue;
        note->event = find_repeating(note->uid_hash);
        if (is_about_event(note))
            events[note->event].has_exceptions = 1;
    }
    for (struct note *note = notes_end - 1; note >= notes; note--)
        if (is_about_event(note) && note->day != NOTE_REPEATS)
            *--kept = *note;
    notes = kept;
}

void unlist_event(int number)
{
    struct note *kept = notes_end;

    sources[events[number].source].events--;
    for (struct note *note = notes_end - 1; note >= notes; note--) {
        if (note->event == number)
            continue;
        *--kept = *note;
        if (kept->event > number)
            kept->event--;
    }
    notes = kept;
    event_count--;
    memmove(&events[number], &events[number + 1],
            (event_count - number) * sizeof(events[0]));
}
