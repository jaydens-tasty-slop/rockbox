/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Dates, times and events as the user reads them. */
#ifndef CALENDAR_TEXTS_H
#define CALENDAR_TEXTS_H

#include "store.h"
#include "lib/ui/ui_date.h"
#include "lib/ui/ui_texts.h"

const char *weekday_name(int day);              /* "Monday" */
const char *weekday_short_name(int day);        /* "Mon" */
const char *month_name(int month);              /* 1: "January" */

#define DATE_TEXT UI_DATE_TEXT

/* "Tue 22 Dec", with the year if it isn't this one */
void format_day(char text[DATE_TEXT], int day);
/* "Tue 22 Dec 2026" */
void format_full_day(char text[DATE_TEXT], int day);
/* "22 Dec" and "22 December": some languages turn the second round */
void format_day_of_month(char text[DATE_TEXT], struct date date);
void format_day_of_long_month(char text[DATE_TEXT], struct date date);
/* "Dec 2026": `month` is its name, long or short */
void format_month(char text[DATE_TEXT], struct date date, const char *month);
/* "Today", "Tomorrow", "Yesterday" or "" */
const char *day_nickname(int day);
/* "14:00", or "2:00 PM" where that is the user's setting */
void format_clock_time(char text[DATE_TEXT], int minute);
/* "UTC+5:30" */
void format_offset(char text[DATE_TEXT], int minutes);

/* What a row shows of an event. The last ones are kept, so that a list that
 * moves doesn't read the card for each frame. */
#define ROW_TEXT 72
struct event_text {
    int event;
    char title[ROW_TEXT], place[40];    /* as they are in the file */
    struct moment start, end;
    bool is_birthday, repeats, is_in_utc, is_unreadable;
    int counts_from;                    /* the year; 0: it doesn't count */
};
#define KEPT_TEXTS 12                   /* more than a screen has rows */
const struct event_text *event_text(int event);
/* Its title, or that it has none */
const char *event_title(const struct event_text *text);
/* Events have changed their numbers */
void event_texts_forget(void);

/* A line about an event, of several parts, in any language */
#define DETAIL_TEXT 160
/* A comma and the part, or the first part */
void add_part(char text[DETAIL_TEXT], const char *part);
/* "09:00 - 10:30, Room 2", "36 years old": what it says on that day */
void format_detail(char text[DETAIL_TEXT], const struct event_text *event,
                   int day);
/* "36 years", or "" */
void format_years(char text[DATE_TEXT], const struct event_text *event,
                  int day);
/* Is it over on that day? */
bool event_is_past(const struct event_text *event, int day);

/* "Every 2 weeks on Mon, Wed" */
void format_repeat(char text[DETAIL_TEXT], const struct repeat *repeat);

#endif
