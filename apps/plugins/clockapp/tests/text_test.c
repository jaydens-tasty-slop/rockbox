/* SPDX-License-Identifier: GPL-2.0-or-later */
/* How times and dates read. */
#include "../../testing/check.h"
#include "../../lib/ui/ui_format.h"
#include "player.h"
#include "../calendar.h"
#include "../state.h"

static const char *duration(int32_t centiseconds, enum precision precision)
{
    static char text[TIME_TEXT];

    format_duration(text, centiseconds, precision);
    return text;
}

static const char *time_left(int32_t centiseconds)
{
    static char text[TIME_TEXT];

    format_time_left(text, centiseconds);
    return text;
}

static const char *end_in(int32_t centiseconds)
{
    static char text[END_TEXT];

    format_end_time(text, end_minute(centiseconds));
    return text;
}

static const char *time_of_day(int hour, int minute)
{
    static char text[TIME_TEXT];

    ui_format_clock(text, TIME_TEXT, hour, minute);
    return text;
}

static const char *date(enum date_format format)
{
    static char text[TIME_TEXT];

    state.face.date_format = format;
    format_date(text, time_now());
    return text;
}

static void test_durations(void)
{
    CHECK_TEXT(duration(0, SECONDS), "0:00");
    CHECK_TEXT(duration(5999, SECONDS), "0:59");
    CHECK_TEXT(duration(6000, SECONDS), "1:00");
    CHECK_TEXT(duration(359999, SECONDS), "59:59");
    CHECK_TEXT(duration(360000, SECONDS), "1:00:00");
    CHECK_TEXT(duration(13460, TENTHS), "2:14.6");
    CHECK_TEXT(duration(13409, HUNDREDTHS), "2:14.09");
    CHECK_TEXT(duration(-1200, SECONDS), "+0:12");
    CHECK_TEXT(duration(INT32_MAX, HUNDREDTHS), "5965:13:56.47");
}

/* 0:00 is the end, not the last second */
static void test_time_left(void)
{
    CHECK_TEXT(time_left(6000), "1:00");
    CHECK_TEXT(time_left(5901), "1:00");
    CHECK_TEXT(time_left(5900), "0:59");
    CHECK_TEXT(time_left(1), "0:01");
    CHECK_TEXT(time_left(0), "0:00");
    CHECK_TEXT(time_left(-99), "+0:00");
    CHECK_TEXT(time_left(-100), "+0:01");
}

static void test_time_of_day(void)
{
    user_settings.timeformat = 0;
    CHECK_TEXT(time_of_day(0, 5), "00:05");
    CHECK_TEXT(time_of_day(22, 47), "22:47");
    user_settings.timeformat = 1;
    CHECK_TEXT(time_of_day(0, 5), "12:05 AM");
    CHECK_TEXT(time_of_day(11, 59), "11:59 AM");
    CHECK_TEXT(time_of_day(12, 0), "12:00 PM");
    CHECK_TEXT(time_of_day(22, 47), "10:47 PM");
}

static void test_end_time(void)
{
    set_clock("Wed 2026-12-23 23:50:00");
    user_settings.timeformat = 0;
    CHECK_TEXT(end_in(5 * CS_PER_MINUTE), "Ends 23:55");
    CHECK_TEXT(end_in(15 * CS_PER_MINUTE), "Ends 00:05");
    CHECK_TEXT(end_in(24 * CS_PER_HOUR), "Ends 23:50");
    user_settings.timeformat = 1;
    CHECK_TEXT(end_in(15 * CS_PER_MINUTE), "Ends 12:05 AM");
}

static void test_dates(void)
{
    set_clock("Tue 2028-02-29 12:00:00");
    CHECK_TEXT(date(DATE_NONE), "");
    CHECK_TEXT(date(DATE_US), "02/29/2028");
    CHECK_TEXT(date(DATE_EUROPEAN), "29/02/2028");
    CHECK_TEXT(date(DATE_JAPANESE), "2028/02/29");
}

int main(void)
{
    test_durations();
    test_time_left();
    test_time_of_day();
    test_end_time();
    test_dates();
    return check_result();
}
