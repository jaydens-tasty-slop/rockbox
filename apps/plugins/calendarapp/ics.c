/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ics.h"
#include "ics_rule.h"
#include "lib/ui/ui_utf8.h"

/* Files say a birthday of an unknown year this way (Apple's first did) */
#define OMITTED_YEAR   1604
/* and here it begins then: a leap year too */
#define STAND_IN_YEAR  1904

struct property {
    const char *name;
    char *parameters;                   /* "TZID=...;VALUE=DATE", or "" */
    char *value;
};

static struct ics_details *details_of(struct ics_reader *reader)
{
    return &reader->details;
}

/* ---- text ---- */

/* false: not a line of the kind NAME;PARAMETERS:VALUE */
static bool split_line(struct property *property, char *line)
{
    static char none[] = "";
    bool is_quoted = false;

    property->name = line;
    property->parameters = none;
    for (char *c = line; *c; c++) {
        if (*c == '"')
            is_quoted = !is_quoted;
        if (is_quoted)
            continue;
        if (*c == ':') {
            *c = '\0';
            property->value = c + 1;
            return true;
        }
        if (*c == ';' && property->parameters == none) {
            *c = '\0';
            property->parameters = c + 1;
        }
    }
    return false;
}

/* The value of a parameter, without quotes; false: it isn't there */
static bool find_parameter(const struct property *property, const char *name,
                           char *value, int size)
{
    const char *text = property->parameters;
    int name_length = rb->strlen(name);

    while (*text) {
        const char *end = text;
        bool is_quoted = false;

        while (*end && (is_quoted || *end != ';'))
            if (*end++ == '"')
                is_quoted = !is_quoted;
        if (end - text > name_length && text[name_length] == '=' &&
            !rb->strncasecmp(text, name, name_length)) {
            text += name_length + 1;
            if (end - text >= 2 && *text == '"' && end[-1] == '"') {
                text++;
                end--;
            }
            copy_text(value, size, text, end - text);
            return true;
        }
        text = *end ? end + 1 : end;
    }
    return false;
}

/* Take the backslashes out of a text, in place: \n \, \; \\ */
static int unescape(char *text)
{
    char *to = text;

    for (const char *from = text; *from; from++) {
        if (*from == '\\' && from[1]) {
            from++;
            *to++ = *from == 'n' || *from == 'N' ? ' ' : *from;
        } else
            *to++ = *from;
    }
    *to = '\0';
    return to - text;
}

static uint32_t hash_of(const char *text)
{
    uint32_t hash = 2166136261u;        /* FNV-1a */

    while (*text)
        hash = (hash ^ (unsigned char)*text++) * 16777619u;
    return hash;
}

/* ---- times ---- */

static bool is_utc_name(const char *zone)
{
    static const char *const names[] = { "UTC", "Etc/UTC", "GMT", "Etc/GMT" };

    for (unsigned i = 0; i < ARRAYLEN(names); i++)
        if (!rb->strcasecmp(zone, names[i]))
            return true;
    return false;
}

/* A time as the user's clock has it. Says what the file gave in *basis. */
static bool read_time(const struct ics_reader *reader,
                      const struct property *property, const char *text,
                      struct moment *moment, enum time_basis *basis)
{
    char zone[ZONE_SIZE];
    bool is_utc;

    if (!ics_moment_read(moment, &is_utc, text))
        return false;
    *basis = TIME_OF_USER;
    if (moment->minute == ALL_DAY)
        return true;
    if (find_parameter(property, "TZID", zone, sizeof(zone)))
        *basis = TIME_IN_ZONE;
    if (is_utc || (*basis == TIME_IN_ZONE && is_utc_name(zone)))
        *basis = TIME_IN_UTC;
    if (*basis == TIME_IN_UTC && reader->zone.is_set) {
        *moment = zone_from_utc(&reader->zone, *moment);
        *basis = TIME_OF_USER;
    }
    return true;
}

/* The time given by a line that has only one */
static struct moment only_time(const struct ics_reader *reader,
                               const struct property *property)
{
    enum time_basis basis;
    struct moment moment;

    if (!read_time(reader, property, property->value, &moment, &basis))
        moment.day = NO_DAY;
    return moment;
}

/* ---- the lines of an event ---- */

static void read_start(struct ics_reader *reader, struct property *property)
{
    struct item *item = &reader->item;
    enum time_basis basis;
    struct moment as_written;
    char year[8];
    bool is_utc;

    if (!ics_moment_read(&as_written, &is_utc, property->value) ||
        !read_time(reader, property, property->value, &item->start, &basis))
        return;
    item->time_basis = basis;
    details_of(reader)->start_shift = item->start.day - as_written.day;
    if (basis == TIME_IN_ZONE)
        find_parameter(property, "TZID", item->zone, ZONE_SIZE);
    item->year_is_unknown = find_parameter(property, "X-APPLE-OMIT-YEAR",
                                           year, sizeof(year));
}

static void read_end(struct ics_reader *reader, struct property *property)
{
    reader->item.end = only_time(reader, property);
}

/* "P1D", "PT1H30M", "P2W"; in minutes */
static void read_duration(struct ics_reader *reader, struct property *property)
{
    const char *text = property->value;
    int number = 0, minutes = 0;
    const int most = LAST_DAY * MINUTES_PER_DAY;

    if (*text == '+')
        text++;
    if (*text++ != 'P')
        return;
    for (; *text; text++) {
        int digit = read_digits(text, 1);
        int unit = *text == 'W' ? 7 * MINUTES_PER_DAY
                 : *text == 'D' ? MINUTES_PER_DAY
                 : *text == 'H' ? 60 : *text == 'M' ? 1 : 0;

        if (digit >= 0) {
            number = MIN(number * 10 + digit, 9999);
            continue;
        }
        minutes = MIN(minutes + number * unit, most);
        number = 0;
    }
    details_of(reader)->duration = minutes;
}

static void read_title(struct ics_reader *reader, struct property *property)
{
    int length = unescape(property->value);

    reader->item.title_was_cut =
        !copy_text(reader->item.title, TITLE_SIZE, property->value, length) ||
        reader->line_was_cut;
}

static void read_place(struct ics_reader *reader, struct property *property)
{
    int length = unescape(property->value);

    copy_text(reader->item.place, PLACE_SIZE, property->value, length);
}

static void read_rule(struct ics_reader *reader, struct property *property)
{
    struct ics_details *details = details_of(reader);
    static struct ics_rule rule;

    if (details->rules++ || reader->line_was_cut ||
        !ics_rule_read(&rule, property->value)) {
        details->has_unread_rule = true;
        return;
    }
    reader->item.repeat = rule.repeat;
    details->until = rule.until;
    details->until_is_utc = rule.until_is_utc;
    details->count = rule.count;
}

static void read_exceptions(struct ics_reader *reader,
                            struct property *property)
{
    struct item *item = &reader->item;
    char *text = property->value, *piece;

    if (reader->line_was_cut)
        item->problems |= PROBLEM_DATES;
    while ((piece = take_piece(&text, ','))) {
        enum time_basis basis;
        struct moment moment;

        if (item->exception_count < MAX_EXCEPTIONS &&
            read_time(reader, property, piece, &moment, &basis))
            item->exceptions[item->exception_count++] = moment.day;
        else
            item->problems |= PROBLEM_DATES;
    }
}

static void read_more_dates(struct ics_reader *reader,
                            struct property *property)
{
    (void)property;
    reader->item.problems |= PROBLEM_DATES;
}

static void read_replaced_day(struct ics_reader *reader,
                              struct property *property)
{
    char range[4];

    reader->item.replaces_day = only_time(reader, property).day;
    /* "this one and all later ones" */
    if (find_parameter(property, "RANGE", range, sizeof(range)))
        reader->item.problems |= PROBLEM_DATES;
}

static void read_status(struct ics_reader *reader, struct property *property)
{
    reader->item.is_cancelled = !rb->strcasecmp(property->value, "CANCELLED");
}

static void read_categories(struct ics_reader *reader,
                            struct property *property)
{
    char *text = property->value, *piece;

    while ((piece = take_piece(&text, ',')))
        if (!rb->strcasecmp(piece, "BIRTHDAY"))
            reader->item.is_birthday = true;
}

static void read_uid(struct ics_reader *reader, struct property *property)
{
    reader->item.uid_hash = hash_of(property->value);
}

static void read_nothing(struct ics_reader *reader, struct property *property)
{
    (void)reader;
    (void)property;
}

static const struct {
    const char *name;
    void (*read)(struct ics_reader *reader, struct property *property);
    bool is_written;                    /* an edit keeps it */
} properties[] = {
    { "DTSTART", read_start, true },
    { "SUMMARY", read_title, true },
    { "RRULE", read_rule, true },
    { "CATEGORIES", read_categories, true },
    { "UID", read_uid, true },
    { "DTSTAMP", read_nothing, true },
    { "DTEND", read_end, false },
    { "DURATION", read_duration, false },
    { "LOCATION", read_place, false },
    { "EXDATE", read_exceptions, false },
    { "RDATE", read_more_dates, false },
    { "RECURRENCE-ID", read_replaced_day, false },
    { "STATUS", read_status, false },
};

static void read_property(struct ics_reader *reader, struct property *property)
{
    for (unsigned i = 0; i < ARRAYLEN(properties); i++) {
        if (rb->strcasecmp(property->name, properties[i].name))
            continue;
        properties[i].read(reader, property);
        if (!properties[i].is_written)
            reader->item.has_more = true;
        return;
    }
    reader->item.has_more = true;
}

/* ---- an event is complete: work out what depends on several lines ---- */

/* Years before 1900 stand for an unknown one, or the event can't be shown */
static void limit_start(struct item *item)
{
    struct date date = date_from_day(item->start.day);

    if (date.year >= FIRST_EVENT_YEAR && date.year <= LAST_YEAR)
        return;
    if (item->repeat.frequency == YEARLY && item->repeat.interval == 1 &&
        date.year < FIRST_EVENT_YEAR) {
        item->year_is_unknown = true;
        date.year = STAND_IN_YEAR;
        if (date_is_valid(date)) {
            item->start.day = day_from_date(date);
            return;
        }
    }
    item->start.day = NO_DAY;
}

static void work_out_end(struct item *item, int duration)
{
    struct moment *start = &item->start, *end = &item->end;
    bool all_day = start->minute == ALL_DAY;

    if (end->day == NO_DAY && duration) {
        int minutes = MAX(start->minute, 0) + duration;
        *end = (struct moment){ start->day + minutes / MINUTES_PER_DAY,
                                all_day ? ALL_DAY : minutes % MINUTES_PER_DAY };
    }
    if (all_day && end->day != NO_DAY)
        end->day = MAX(end->day - 1, start->day);   /* it says the day after */
    if (all_day != (end->minute == ALL_DAY) || end->day < start->day ||
        end->day > LAST_DAY ||
        (end->day == start->day && end->minute < start->minute))
        end->day = NO_DAY;
}

/* The day on which the rule has given `count` days; NO_DAY: not by 2099 */
static int day_of_count(const struct item *item, int count)
{
    int day = item->start.day - 1;

    while (count-- > 0) {
        day = repeat_next(&item->repeat, item->start.day, day + 1, LAST_DAY);
        if (day == NO_DAY)
            break;
    }
    return day;
}

/* The last day the event may begin on again, as UNTIL gives it */
static int day_of_until(const struct ics_reader *reader)
{
    struct moment until = reader->details.until;
    struct moment start = reader->item.start;
    /* midnight in UTC stands for the day where there are no times */
    bool is_day = start.minute == ALL_DAY && until.minute == 0;

    if (reader->details.until_is_utc && reader->zone.is_set && !is_day)
        until = zone_from_utc(&reader->zone, until);
    if (until.minute != ALL_DAY && start.minute != ALL_DAY &&
        until.minute < start.minute)
        until.day--;
    return until.day;
}

static void work_out_repeat(struct ics_reader *reader)
{
    const struct ics_details *details = details_of(reader);
    struct item *item = &reader->item;

    if (details->has_unread_rule) {
        memset(&item->repeat, 0, sizeof(item->repeat));
        item->problems |= PROBLEM_RULE;
        return;
    }
    if (item->repeat.frequency == ONCE)
        return;
    item->repeat.day_shift = details->start_shift;
    repeat_simplify(&item->repeat, item->start.day);
    if (details->count)
        item->last_start = day_of_count(item, details->count);
    if (details->until.day != NO_DAY)
        item->last_start = day_of_until(reader);
}

static void complete_event(struct ics_reader *reader)
{
    struct item *item = &reader->item;

    if (item->start.day != NO_DAY)
        limit_start(item);
    if (item->start.day == NO_DAY)
        return;
    work_out_repeat(reader);
    work_out_end(item, details_of(reader)->duration);
    item->counts_years = item->is_birthday && !item->year_is_unknown;
}

/* ---- the lines of a file ---- */

static void begin_event(struct ics_reader *reader)
{
    item_clear(&reader->item);
    memset(details_of(reader), 0, sizeof(struct ics_details));
    details_of(reader)->until.day = NO_DAY;
    reader->item.offset = reader->line_start;
    reader->depth = 1;
}

/* Events are never in one another. If the end of one is missing, or that of
 * a part of it, the next still counts. */
static void enter_component(struct ics_reader *reader, const char *name)
{
    if (!rb->strcasecmp(name, "VEVENT"))
        begin_event(reader);
    else if (!rb->strcasecmp(name, "VCALENDAR"))
        reader->depth = 0;
    else if (reader->depth > 0) {
        reader->depth++;                /* an alarm: none of its lines count */
        reader->item.has_more = true;
    }
}

/* true: it ends an event */
static bool leave_component(struct ics_reader *reader, const char *name)
{
    if (!rb->strcasecmp(name, "VCALENDAR")) {
        reader->calendar_end = reader->line_start;
        reader->depth = 0;
    }
    if (reader->depth > 1 && rb->strcasecmp(name, "VEVENT"))
        reader->depth--;
    if (reader->depth == 0 || rb->strcasecmp(name, "VEVENT"))
        return false;
    reader->depth = 0;
    reader->item.size = reader->position - reader->item.offset;
    complete_event(reader);
    return true;
}

static bool use_line(struct ics_reader *reader)
{
    struct property property;

    reader->line[reader->line_length] = '\0';
    if (!split_line(&property, reader->line))
        return false;
    if (!rb->strcasecmp(property.name, "END"))
        return leave_component(reader, property.value);
    if (!rb->strcasecmp(property.name, "BEGIN"))
        enter_component(reader, property.value);
    else if (reader->depth == 1)
        read_property(reader, &property);
    else if (reader->depth == 0 &&
             !rb->strcasecmp(property.name, "X-WR-CALNAME"))
        copy_text(reader->calendar_name, ICS_NAME_SIZE, property.value,
                  unescape(property.value));
    return false;
}

static void begin_line(struct ics_reader *reader)
{
    reader->line_length = 0;
    reader->line_was_cut = false;
    reader->line_has_ended = false;
    reader->line_start = reader->position;
}

/* The line that has ended is done, now that the next is known not to go on
 * with it */
static bool take_line(struct ics_reader *reader)
{
    bool is_event = use_line(reader);

    begin_line(reader);
    return is_event;
}

static void add_to_line(struct ics_reader *reader, char byte)
{
    static const char mark[] = "\xef\xbb\xbf";      /* before the first line */

    if (byte == '\r')
        return;
    if (reader->position < 3 && byte == mark[reader->position])
        return;
    if (reader->line_length < ICS_LINE_SIZE - 1)
        reader->line[reader->line_length++] = byte ? byte : ' ';
    else
        reader->line_was_cut = true;
}

void ics_start(struct ics_reader *reader, const struct zone *zone,
               uint32_t offset)
{
    memset(reader, 0, sizeof(*reader));
    reader->zone = *zone;
    reader->position = offset;
    begin_line(reader);
}

bool ics_read(struct ics_reader *reader, const char *data, int size, int *used)
{
    for (int i = 0; i < size; i++) {
        if (reader->line_has_ended) {
            if (data[i] == ' ' || data[i] == '\t') {
                reader->line_has_ended = false;     /* it goes on */
                reader->position++;
                continue;
            }
            if (take_line(reader)) {
                *used = i;
                return true;
            }
        }
        if (data[i] == '\n')
            reader->line_has_ended = true;
        else
            add_to_line(reader, data[i]);
        reader->position++;
    }
    *used = size;
    return false;
}

bool ics_finish(struct ics_reader *reader)
{
    return take_line(reader);
}

/* ---- writing ---- */

#define MOST_IN_A_LINE 75               /* bytes, as the standard asks */

struct writer { char *text; int length, in_line; };

static void put_byte(struct writer *writer, char byte)
{
    if (writer->length < ICS_EVENT_SIZE - 1)
        writer->text[writer->length++] = byte;
    writer->in_line++;
}

/* A line that is too long goes on in the next, after a space. Not within a
 * character. */
static void put_text(struct writer *writer, const char *text)
{
    for (; *text; text++) {
        bool starts_character = !ui_utf8_is_inside(text);

        if (starts_character && writer->in_line > MOST_IN_A_LINE - 5) {
            put_byte(writer, '\r');
            put_byte(writer, '\n');
            writer->in_line = 0;
            put_byte(writer, ' ');
        }
        put_byte(writer, *text);
    }
}

static void put_escaped(struct writer *writer, const char *text)
{
    char pair[3] = "\\";

    for (; *text; text++) {
        char one[2] = { *text };

        pair[1] = *text;
        put_text(writer, *text == ',' || *text == ';' || *text == '\\' ? pair
                                                                       : one);
    }
}

static void end_line(struct writer *writer)
{
    put_byte(writer, '\r');
    put_byte(writer, '\n');
    writer->in_line = 0;
}

static void put_whole_line(struct writer *writer, const char *text)
{
    put_text(writer, text);
    end_line(writer);
}

static void put_start(struct writer *writer, const struct item *item)
{
    struct date date = date_from_day(item->start.day);
    char line[64];

    if (item->year_is_unknown)
        rb->snprintf(line, sizeof(line),
                     "DTSTART;VALUE=DATE;X-APPLE-OMIT-YEAR=%d:%04d%02d%02d",
                     OMITTED_YEAR, OMITTED_YEAR, date.month, date.day);
    else if (item->start.minute == ALL_DAY)
        rb->snprintf(line, sizeof(line), "DTSTART;VALUE=DATE:%04d%02d%02d",
                     date.year, date.month, date.day);
    else
        rb->snprintf(line, sizeof(line), "DTSTART:%04d%02d%02dT%02d%02d00",
                     date.year, date.month, date.day,
                     item->start.minute / 60, item->start.minute % 60);
    put_whole_line(writer, line);
}

int ics_write(char text[ICS_EVENT_SIZE], const struct item *item,
              uint32_t unique, struct moment now)
{
    struct writer writer = { .text = text };
    struct date today = date_from_day(now.day);
    char line[96];

    put_whole_line(&writer, "BEGIN:VEVENT");
    rb->snprintf(line, sizeof(line), "UID:%08lx-%d@rockbox",
                 (unsigned long)unique, now.day);
    put_whole_line(&writer, line);
    rb->snprintf(line, sizeof(line), "DTSTAMP:%04d%02d%02dT%02d%02d00Z",
                 today.year, today.month, today.day, now.minute / 60,
                 now.minute % 60);
    put_whole_line(&writer, line);
    put_start(&writer, item);
    if (item->repeat.frequency != ONCE) {
        rb->strcpy(line, "RRULE:");
        ics_rule_write(line + 6, sizeof(line) - 6, &item->repeat);
        put_whole_line(&writer, line);
    }
    if (item->is_birthday)
        put_whole_line(&writer, "CATEGORIES:BIRTHDAY");
    put_text(&writer, "SUMMARY:");
    put_escaped(&writer, item->title);
    end_line(&writer);
    put_whole_line(&writer, "END:VEVENT");
    text[writer.length] = '\0';
    return writer.length;
}
