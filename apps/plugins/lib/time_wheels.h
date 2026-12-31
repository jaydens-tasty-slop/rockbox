/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Wheels for a time of day and for a date. A time has 12 or 24 hours, as the
 * user has set it, and a day is never beyond the end of its month. */
#ifndef LIB_TIME_WHEELS_H
#define LIB_TIME_WHEELS_H

#include "lib/wheel_row.h"

/* Their places in wheels[], and their ids in the order Right goes through
 * them. The month is 0 to 11. */
enum { WHEEL_HOUR, WHEEL_MINUTE, WHEEL_HALF,
       WHEEL_DAY, WHEEL_MONTH, WHEEL_YEAR };
enum { ID_WHEEL_HOUR = 1, ID_WHEEL_MINUTE, ID_WHEEL_HALF,
       ID_WHEEL_DAY, ID_WHEEL_MONTH, ID_WHEEL_YEAR };
#define DATE_WHEELS 3

/* ---- the time ---- */

void time_wheels_set_up(int hour, int minute);
/* 0 to 23; the minute is the value of its wheel */
int time_wheels_hour(void);
/* 3 with AM and PM, else 2 */
int time_wheels_count(void);
void time_wheels_draw(struct rect r);
/* true: the time may have changed */
bool time_wheels_event(const struct ui_event *event);
/* step_through_fields() from the hour on, where the wheel with AM and PM may
 * be missing */
bool step_through_time(const struct ui_event *event, int last_id);
/* Then the screen is left. In a language read from the right the minute is on
 * that side of the hour, and would get the focus. */
bool is_back_from_hour(const struct ui_event *event);

/* ---- the date ---- */

/* From first_year to CLOCK_LAST_YEAR */
void date_wheels_set_up(const struct tm *date, int first_year);
void date_wheels_draw(struct rect r);
/* true: the date may have changed */
bool date_wheels_event(const struct ui_event *event);

/* What both show; the weekday isn't in it */
struct tm time_and_date_on_wheels(void);

#endif
