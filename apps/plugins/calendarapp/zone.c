/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "zone.h"

/* Far more than can be shown, and in minutes still within an int */
#define MOST_DAYS 100000

/* Minutes since the start of 1970 */
static int minutes_of(struct moment moment)
{
    return moment.day * MINUTES_PER_DAY + moment.minute;
}

static struct moment moment_of(int minutes)
{
    int day = divide_down(minutes, MINUTES_PER_DAY);

    return (struct moment){ day, minutes - day * MINUTES_PER_DAY };
}

/* `index` 0: the first Sunday of the month, -1: the last */
static int sunday_of(int year, int month, int index)
{
    int first = day_from_date((struct date){ year, month, 1 });
    int last = first + ui_days_in_month(year, month) - 1;

    if (index < 0)
        return last - (weekday_of(last) + 1) % 7;
    return first + 6 - weekday_of(first) + index * 7;
}

static bool is_summer(const struct zone *zone, int utc_minutes)
{
    int year = date_from_day(divide_down(utc_minutes, MINUTES_PER_DAY)).year;
    int start, end;

    switch (zone->summer_time) {
    case SUMMER_EUROPE:                 /* everywhere at 1:00 UTC */
        start = sunday_of(year, 3, -1) * MINUTES_PER_DAY + 60;
        end = sunday_of(year, 10, -1) * MINUTES_PER_DAY + 60;
        break;
    case SUMMER_NORTH_AMERICA:          /* at 2:00 on the clock as it is */
        start = sunday_of(year, 3, 1) * MINUTES_PER_DAY + 120 - zone->offset;
        end = sunday_of(year, 11, 0) * MINUTES_PER_DAY + 60 - zone->offset;
        break;
    default:
        return false;
    }
    return utc_minutes >= start && utc_minutes < end;
}

struct moment zone_from_utc(const struct zone *zone, struct moment utc)
{
    if (abs(utc.day) > MOST_DAYS)
        return utc;

    int minutes = minutes_of(utc);
    return moment_of(minutes + zone->offset +
                     (is_summer(zone, minutes) ? 60 : 0));
}
