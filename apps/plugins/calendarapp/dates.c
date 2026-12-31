/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "dates.h"

/* The calendar repeats after this many years */
#define YEARS_PER_CYCLE 400
#define DAYS_PER_CYCLE  146097

/* Years are counted from March here, so that the leap day is the last one:
 * days from 1 March of the year 0 to 1 January 1970 */
#define DAYS_TO_1970 719468

int divide_down(int a, int b)
{
    return a >= 0 ? a / b : -((-a + b - 1) / b);
}

bool date_is_valid(struct date date)
{
    return date.year >= 1 && date.year <= 9999 &&
           date.month >= 1 && date.month <= 12 &&
           date.day >= 1 && date.day <= ui_days_in_month(date.year, date.month);
}

/* Days from 1 March to the first of a month counted from March (0..11) */
static int days_before_month(int month_from_march)
{
    return (153 * month_from_march + 2) / 5;
}

int day_from_date(struct date date)
{
    int year = date.month > 2 ? date.year : date.year - 1;
    int cycle = divide_down(year, YEARS_PER_CYCLE);
    int year_of_cycle = year - cycle * YEARS_PER_CYCLE;
    int day_of_year = days_before_month((date.month + 9) % 12) + date.day - 1;
    int day_of_cycle = year_of_cycle * 365 + year_of_cycle / 4 -
                       year_of_cycle / 100 + day_of_year;

    return cycle * DAYS_PER_CYCLE + day_of_cycle - DAYS_TO_1970;
}

struct date date_from_day(int day)
{
    day += DAYS_TO_1970;

    int cycle = divide_down(day, DAYS_PER_CYCLE);
    int day_of_cycle = day - cycle * DAYS_PER_CYCLE;
    /* without the leap days before it every year has 365 */
    int year_of_cycle = (day_of_cycle - day_of_cycle / 1460 +
                         day_of_cycle / 36524 - day_of_cycle / 146096) / 365;
    int day_of_year = day_of_cycle - (year_of_cycle * 365 + year_of_cycle / 4 -
                                      year_of_cycle / 100);
    int month_from_march = (5 * day_of_year + 2) / 153;
    int month = month_from_march < 10 ? month_from_march + 3
                                      : month_from_march - 9;

    return (struct date){
        .year = cycle * YEARS_PER_CYCLE + year_of_cycle + (month <= 2 ? 1 : 0),
        .month = month,
        .day = day_of_year - days_before_month(month_from_march) + 1,
    };
}

int weekday_of(int day)
{
    int since_monday = day + 3;         /* 1 January 1970 was a Thursday */

    return since_monday - divide_down(since_monday, 7) * 7;
}

int iso_week_of(int day)
{
    int thursday = day - weekday_of(day) + 3;
    struct date new_year = { date_from_day(thursday).year, 1, 1 };

    return (thursday - day_from_date(new_year)) / 7 + 1;
}

int add_months(int day, int months)
{
    struct date date = date_from_day(day);
    int month = date.year * 12 + date.month - 1 + months;

    date.year = divide_down(month, 12);
    date.month = month - date.year * 12 + 1;
    date.day = MIN(date.day, ui_days_in_month(date.year, date.month));
    return day_from_date(date);
}

int month_start(int day)
{
    return day - date_from_day(day).day + 1;
}
