/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "memo.h"

#define DATE_LENGTH 8                   /* DDMMYYYY */
#define HEAD_LENGTH (DATE_LENGTH + 2)

enum memo_type { MEMO_WEEKLY, MEMO_MONTHLY, MEMO_YEARLY, MEMO_ONCE };

static const uint8_t choices[] = {
    [MEMO_WEEKLY] = REPEAT_WEEKLY, [MEMO_MONTHLY] = REPEAT_MONTHLY,
    [MEMO_YEARLY] = REPEAT_YEARLY, [MEMO_ONCE] = REPEAT_ONCE,
};

/* Can an event begin on the date? */
static bool is_usable(struct date date)
{
    return date_is_valid(date) && date.year >= FIRST_EVENT_YEAR &&
           date.year <= LAST_YEAR;
}

/* The date an event of this type begins on. The old plugin looks only at
 * the parts of the date that the type needs, so the others may be anything:
 * it then begins in 1900. false: a part it needs is wrong. */
static bool find_start(struct date *date, enum memo_type type)
{
    const struct date long_ago = { FIRST_EVENT_YEAR, 1, 1 };

    if (is_usable(*date))
        return true;
    switch (type) {
    case MEMO_WEEKLY:
        *date = long_ago;
        return true;
    case MEMO_MONTHLY:
        *date = (struct date){ long_ago.year, long_ago.month, date->day };
        return date_is_valid(*date);
    case MEMO_YEARLY:
        date->year = FIRST_EVENT_YEAR + 4;      /* a leap year */
        return date_is_valid(*date);
    default:
        return false;
    }
}

/* On a Sunday the old plugin could write the weekday as -1 */
static bool read_weekday_and_type(const char **text, const char *end,
                                  int *weekday, int *type)
{
    if (end - *text >= 3 && (*text)[0] == '-' && (*text)[1] == '1') {
        *weekday = 6;
        *text += 2;
    } else {
        *weekday = read_digits(*text, 1);
        *text += 1;
    }
    *type = MIN(read_digits(*text, 1), MEMO_ONCE);
    *text += 1;
    return *weekday >= 0 && *weekday < 7 && *type >= 0;
}

/* false: the line says no event */
static bool read_event(struct item *item, const char *line, int length)
{
    const char *text = line + DATE_LENGTH, *end = line + length;
    int weekday, type;

    if (end - line < HEAD_LENGTH)
        return false;

    struct date date = {
        .day = read_digits(line, 2), .month = read_digits(line + 2, 2),
        .year = read_digits(line + 4, 4),
    };
    bool has_year = is_usable(date);

    if (!read_weekday_and_type(&text, end, &weekday, &type) ||
        !find_start(&date, type))
        return false;
    item->title_was_cut = !copy_text(item->title, TITLE_SIZE, text,
                                     end - text);
    item->start.day = day_from_date(date);
    item->repeat = repeat_from_choice(choices[type], date);
    if (type == MEMO_WEEKLY)            /* the weekday is what counts */
        item->start.day += (weekday - weekday_of(item->start.day) + 7) % 7;
    item->end = item->start;
    item->counts_years = type == MEMO_YEARLY && has_year;
    return true;
}

/* ---- the lines of a file ---- */

static void begin_line(struct memo_reader *reader)
{
    reader->line_length = 0;
    reader->line_was_cut = false;
    reader->line_start = reader->position;
}

/* true: the line, which has ended, wasn't empty */
static bool take_line(struct memo_reader *reader)
{
    struct item *item = &reader->item;
    int length = reader->line_length;

    if (length > 0) {
        item_clear(item);
        if (!read_event(item, reader->line, length))
            item->start.day = NO_DAY;
        item->title_was_cut |= reader->line_was_cut;
        item->offset = reader->line_start;
        item->size = reader->position - reader->line_start;
    }
    begin_line(reader);
    return length > 0;
}

void memo_start(struct memo_reader *reader, uint32_t offset)
{
    reader->position = offset;
    begin_line(reader);
}

bool memo_read(struct memo_reader *reader, const char *data, int size,
               int *used)
{
    for (int i = 0; i < size; i++) {
        reader->position++;
        if (data[i] == '\n') {
            if (take_line(reader)) {
                *used = i + 1;
                return true;
            }
        } else if (data[i] == '\r')
            continue;
        else if (reader->line_length < (int)sizeof(reader->line))
            reader->line[reader->line_length++] = data[i];
        else
            reader->line_was_cut = true;
    }
    *used = size;
    return false;
}

bool memo_finish(struct memo_reader *reader)
{
    return take_line(reader);
}

/* ---- writing ---- */

static int type_of(const struct item *item)
{
    enum repeat_choice choice = repeat_choice_of(
        &item->repeat, date_from_day(item->start.day));

    for (unsigned type = 0; type < ARRAYLEN(choices); type++)
        if (choices[type] == choice)
            return type;
    return -1;
}

bool memo_can_hold(const struct item *item)
{
    int type = type_of(item);

    return type >= 0 && item->start.minute == ALL_DAY &&
           !item->is_birthday && item->counts_years == (type == MEMO_YEARLY) &&
           rb->strlen(item->title) < MEMO_TITLE_SIZE;
}

int memo_write(char line[MEMO_LINE_SIZE], const struct item *item)
{
    struct date date = date_from_day(item->start.day);

    return rb->snprintf(line, MEMO_LINE_SIZE, "%02d%02d%04d%d%d%s\n",
                        date.day, date.month, date.year,
                        weekday_of(item->start.day), type_of(item),
                        item->title);
}
