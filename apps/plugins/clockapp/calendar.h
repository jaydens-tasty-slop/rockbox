/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The time of day and the date, and times as text. */
#ifndef CLOCK_CALENDAR_H
#define CLOCK_CALENDAR_H

#include "plugin.h"

#define SECONDS_PER_DAY (24 * 60 * 60)

/* false: the player has forgotten the time */
bool time_is_set(void);
const struct tm *time_now(void);
/* A count of seconds for differences only: it takes no account of the time
 * zone. 0: the time isn't set. */
int32_t seconds_now(void);

int second_of_day(const struct tm *time);

/* A time, also with AM or PM in any language, fits in this */
#define TIME_TEXT 32

enum precision { SECONDS, TENTHS, HUNDREDTHS };
/* "2:14", "1:02:14", with TENTHS "2:14.6", from centiseconds. A negative time
 * is overtime: "+0:12". */
void format_duration(char text[TIME_TEXT], int32_t duration,
                     enum precision precision);
/* A time that is running down, rounded up so that 0:00 is the end */
void format_time_left(char text[TIME_TEXT], int32_t left);

/* When something ends that takes this long from now, as a minute of the day */
int end_minute(int32_t left);
#define END_TEXT 64
/* "Ends 22:52" */
void format_end_time(char text[END_TEXT], int minute_of_day);

/* "16/12/2026", or as the clock face's setting has it; "" for no date */
void format_date(char text[TIME_TEXT], const struct tm *time);

#endif
