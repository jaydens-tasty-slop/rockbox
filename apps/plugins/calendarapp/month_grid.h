/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The days of a month in weeks, with dots for the calendars that have events
 * on them. A small screen has only the month's own days and one row of
 * smaller dots. */
#ifndef CALENDAR_MONTH_GRID_H
#define CALENDAR_MONTH_GRID_H

#include "lib/ui/ui.h"

#define GRID_WEEKS 6

/* The letters over the columns */
void weekday_row_draw(struct rect r);

/* How many of the grid's rows the month needs */
int month_grid_weeks(int first_day);

/* The month that begins on `first_day`. r may be partly off the screen. */
void month_grid_draw(struct rect r, int first_day);

/* The day at a point of the grid; NO_DAY: none there */
int month_grid_day_at(struct rect r, int first_day, int x, int y);

#endif
