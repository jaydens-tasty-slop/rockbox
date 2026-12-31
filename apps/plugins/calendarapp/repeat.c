/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "repeat.h"

/* ---- the days of one month ---- */

static uint32_t first_days(int count)
{
    return count >= 32 ? 0xffffffff : (1u << count) - 1;
}

/* The bits 0..length-1 the other way round */
static uint32_t counted_from_end(uint32_t days, int length)
{
    uint32_t reversed = 0;

    for (int i = 0; i < length; i++)
        if (days & (1u << i))
            reversed |= 1u << (length - 1 - i);
    return reversed;
}

static bool ordinal_matches(const struct repeat *repeat, int index, int length)
{
    int from_start = index / 7;
    int from_end = (length - 1 - index) / 7;

    return !repeat->ordinals || (repeat->ordinals & (1 << from_start)) ||
           (repeat->ordinals & (1 << (FIRST_LAST_ORDINAL + from_end)));
}

static uint32_t days_on_weekdays(const struct repeat *repeat, int first_day,
                                 int length)
{
    int first_weekday = weekday_of(first_day);
    uint32_t days = 0;

    for (int i = 0; i < length; i++)
        if ((repeat->weekdays & (1 << (first_weekday + i) % 7)) &&
            ordinal_matches(repeat, i, length))
            days |= 1u << i;
    return days;
}

/* Only the `position`th day of the set, from the end if it is negative */
static uint32_t only_position(uint32_t days, int position, int length)
{
    int step = position < 0 ? -1 : 1, left = abs(position);

    for (int i = position < 0 ? length - 1 : 0; i >= 0 && i < length; i += step)
        if ((days & (1u << i)) && --left == 0)
            return 1u << i;
    return 0;
}

static bool month_matches(const struct repeat *repeat, struct date start,
                          int month)
{
    bool any_month = repeat->frequency != YEARLY || repeat->weekdays ||
                     repeat->month_days || repeat->last_days;

    if (repeat->months)
        return repeat->months & (1 << (month - 1));
    return any_month || month == start.month;
}

/* The days the rule gives in a month, bit 0 the 1st */
static uint32_t days_in(const struct repeat *repeat, struct date start,
                        struct date first)
{
    int length = ui_days_in_month(first.year, first.month);
    uint32_t days = first_days(length);

    if (!month_matches(repeat, start, first.month))
        return 0;
    if (repeat->month_days || repeat->last_days)
        days &= repeat->month_days |
                counted_from_end(repeat->last_days, length);
    else if (!repeat->weekdays)
        days &= 1u << (start.day - 1);
    if (repeat->weekdays)
        days &= days_on_weekdays(repeat, day_from_date(first), length);
    if (repeat->position)
        days = only_position(days, repeat->position, length);
    return days;
}

/* ---- month by month: monthly and yearly rules ---- */

static bool month_counts(const struct repeat *repeat, struct date start,
                         struct date month)
{
    int years = month.year - start.year;

    if (repeat->frequency == YEARLY)
        return years % repeat->interval == 0;
    return (years * 12 + month.month - start.month) % repeat->interval == 0;
}

static int next_by_month(const struct repeat *repeat, int start, int from,
                         int limit)
{
    struct date start_date = date_from_day(start);
    int first_day = month_start(from);
    uint32_t earlier = first_days(from - first_day);

    while (first_day <= limit) {
        struct date first = date_from_day(first_day);

        if (month_counts(repeat, start_date, first)) {
            uint32_t days = days_in(repeat, start_date, first) & ~earlier;
            if (days)
                return first_day + __builtin_ctz(days);
        }
        first_day += ui_days_in_month(first.year, first.month);
        earlier = 0;
    }
    return NO_DAY;
}

/* ---- day by day: daily and weekly rules ---- */

static int week_of(const struct repeat *repeat, int day)
{
    return divide_down(day + 3 - repeat->week_start, 7);
}

static bool day_counts(const struct repeat *repeat, int start, int day)
{
    int weekdays = repeat->weekdays;

    if (repeat->frequency == DAILY) {
        if ((day - start) % repeat->interval)
            return false;
        return !weekdays || (weekdays & (1 << weekday_of(day)));
    }
    if (!weekdays)
        weekdays = 1 << weekday_of(start);
    return (weekdays & (1 << weekday_of(day))) &&
           (week_of(repeat, day) - week_of(repeat, start)) %
           repeat->interval == 0;
}

/* BYMONTH and BYMONTHDAY leave some of a daily or weekly rule's days out */
static bool date_passes(const struct repeat *repeat, int day)
{
    if (!repeat->months && !repeat->month_days && !repeat->last_days)
        return true;

    struct date date = date_from_day(day);
    int days_left = ui_days_in_month(date.year, date.month) - date.day;
    bool any_day = !repeat->month_days && !repeat->last_days;

    if (repeat->months && !(repeat->months & (1 << (date.month - 1))))
        return false;
    return any_day || (repeat->month_days & (1u << (date.day - 1))) ||
           (repeat->last_days & (1u << days_left));
}

static int next_by_day(const struct repeat *repeat, int start, int from,
                       int limit)
{
    for (int day = from; day <= limit; day++)
        if (day_counts(repeat, start, day) && date_passes(repeat, day))
            return day;
    return NO_DAY;
}

/* ---- */

int repeat_next(const struct repeat *repeat, int start, int from, int limit)
{
    int shift = repeat->day_shift, next;

    from = MAX(from, start);
    if (from > limit)
        return NO_DAY;
    switch (repeat->frequency) {
    case ONCE:
        return from == start ? start : NO_DAY;
    case DAILY:
    case WEEKLY:
        next = next_by_day(repeat, start - shift, from - shift, limit - shift);
        break;
    default:
        next = next_by_month(repeat, start - shift, from - shift,
                             limit - shift);
        break;
    }
    return next == NO_DAY || next + shift > limit ? NO_DAY : next + shift;
}

void repeat_simplify(struct repeat *repeat, int start)
{
    int first = start - repeat->day_shift;
    struct date date = date_from_day(first);
    bool only_this_month = repeat->months == 1 << (date.month - 1);
    bool only_this_day = repeat->month_days == 1u << (date.day - 1) &&
                         !repeat->last_days && !repeat->weekdays &&
                         !repeat->position;

    if (repeat->interval == 1)
        repeat->week_start = 0;
    if (repeat->frequency == WEEKLY &&
        repeat->weekdays == 1 << weekday_of(first))
        repeat->weekdays = 0;
    if (repeat->frequency == YEARLY && only_this_month && only_this_day)
        repeat->months = repeat->month_days = 0;
    if (repeat->frequency == MONTHLY && !repeat->months && only_this_day)
        repeat->month_days = 0;
}

/* ---- the user's choices ---- */

/* The day, or the last one of a month that is shorter: the last of those up
 * to it that the month has */
static void or_last_day(struct repeat *repeat, int day)
{
    const int always_there = 28;

    if (day == 31)
        repeat->last_days = 1;
    else if (day > always_there) {
        repeat->month_days = first_days(day) & ~first_days(always_there - 1);
        repeat->position = -1;
    }
}

struct repeat repeat_from_choice(enum repeat_choice choice, struct date start)
{
    static const uint8_t frequencies[REPEAT_CHOICES] = {
        ONCE, DAILY, WEEKLY, WEEKLY, MONTHLY, YEARLY
    };
    struct repeat repeat = { .frequency = frequencies[choice] };

    if (choice == REPEAT_ONCE)
        return repeat;
    repeat.interval = choice == REPEAT_TWO_WEEKS ? 2 : 1;
    if (choice == REPEAT_MONTHLY)
        or_last_day(&repeat, start.day);
    if (choice == REPEAT_YEARLY && start.month == 2 && start.day == 29) {
        repeat.months = 1 << 1;
        repeat.last_days = 1;
    }
    return repeat;
}

enum repeat_choice repeat_choice_of(const struct repeat *repeat,
                                    struct date start)
{
    int choice = 0;

    while (choice < REPEAT_CHOICES) {
        struct repeat candidate = repeat_from_choice(choice, start);
        if (!memcmp(&candidate, repeat, sizeof(candidate)))
            break;
        choice++;
    }
    return choice;
}
