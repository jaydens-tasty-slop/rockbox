/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Dates of the Gregorian calendar. A day is a number: days since 1 January
 * 1970, negative before it, so that days can be compared and counted. Plain
 * arithmetic, right for every year from 1 to 9999. */
#ifndef CALENDAR_DATES_H
#define CALENDAR_DATES_H

#include "plugin.h"
#include "lib/ui/ui_numbers.h"

#define NO_DAY INT_MIN

#define MINUTES_PER_DAY (24 * 60)

struct date { int year, month, day; };          /* month: 1..12 */

bool date_is_valid(struct date date);

int day_from_date(struct date date);
struct date date_from_day(int day);

/* 0: Monday ... 6: Sunday */
int weekday_of(int day);
/* The number of the week as ISO 8601 has it: Monday first, and week 1 is the
 * one with the year's first Thursday */
int iso_week_of(int day);

/* The same day of another month, or its last day if it is shorter */
int add_months(int day, int months);
/* The first of the day's month */
int month_start(int day);

/* a / b rounded down, also for negative a */
int divide_down(int a, int b);

#endif
