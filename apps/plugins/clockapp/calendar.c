/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "calendar.h"
#include "clock.h"
#include "state.h"
#include "lib/set_clock.h"
#include "lib/ui/ui_format.h"

const struct tm *time_now(void)
{
    return rb->get_time();
}

bool time_is_set(void)
{
    return clock_is_set(time_now());
}

int32_t seconds_now(void)
{
    struct tm copy = *time_now();       /* mktime() writes to it */

    return time_is_set() ? (int32_t)rb->mktime(&copy) : 0;
}

int second_of_day(const struct tm *time)
{
    return (time->tm_hour * 60 + time->tm_min) * 60 + time->tm_sec;
}

void format_duration(char text[TIME_TEXT], int32_t duration,
                     enum precision precision)
{
    const char *sign = duration < 0 ? "+" : "";
    int total = abs((int)duration);
    int hours = total / CS_PER_HOUR;
    int minutes = total / CS_PER_MINUTE % 60;
    int seconds = total / CS_PER_SECOND % 60;
    int hundredths = total % CS_PER_SECOND;
    int length;

    if (hours)
        rb->snprintf(text, TIME_TEXT, "%s%d:%02d:%02d", sign, hours, minutes,
                     seconds);
    else
        rb->snprintf(text, TIME_TEXT, "%s%d:%02d", sign, minutes, seconds);
    length = rb->strlen(text);
    if (precision == TENTHS)
        rb->snprintf(text + length, TIME_TEXT - length, ".%d",
                     hundredths / 10);
    else if (precision == HUNDREDTHS)
        rb->snprintf(text + length, TIME_TEXT - length, ".%02d", hundredths);
}

void format_time_left(char text[TIME_TEXT], int32_t left)
{
    if (left > 0)
        left += CS_PER_SECOND - 1;
    format_duration(text, left, SECONDS);
}

int end_minute(int32_t left)
{
    int seconds = (left + CS_PER_SECOND - 1) / CS_PER_SECOND;

    return (second_of_day(time_now()) + seconds) % SECONDS_PER_DAY / 60;
}

void format_end_time(char text[END_TEXT], int minute_of_day)
{
    char time[TIME_TEXT];

    ui_format_clock(time, TIME_TEXT, minute_of_day / 60, minute_of_day % 60);
    ui_format(text, END_TEXT, ui_tr(CLOCK_ENDS), time);
}

void format_date(char text[TIME_TEXT], const struct tm *time)
{
    int year = time->tm_year + 1900, month = time->tm_mon + 1;
    int day = time->tm_mday;

    text[0] = '\0';
    switch (state.face.date_format) {
    case DATE_US:
        rb->snprintf(text, TIME_TEXT, "%02d/%02d/%d", month, day, year);
        break;
    case DATE_EUROPEAN:
        rb->snprintf(text, TIME_TEXT, ui_tr(CLOCK_DAY_MONTH_YEAR), day, month,
                     year);
        break;
    case DATE_JAPANESE:
        rb->snprintf(text, TIME_TEXT, "%d/%02d/%02d", year, month, day);
        break;
    }
}
