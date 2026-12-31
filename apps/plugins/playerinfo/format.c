/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "format.h"
#include "lib/ui/ui_date.h"
#include "lib/ui/ui_format.h"
#include "lib/ui/ui_number_signs.h"
#include "lib/ui/ui_texts.h"
#include "plugintexts/playerinfo.h"

#define SECONDS_MINUTE 60
#define SECONDS_HOUR   (60 * SECONDS_MINUTE)
#define SECONDS_DAY    (24 * SECONDS_HOUR)

/* "{1} ... {2}" with two numbers */
static void format_two(char *text, size_t size, const char *format,
                       unsigned first, unsigned second)
{
    char first_text[12], second_text[12];

    rb->snprintf(first_text, sizeof(first_text), "%u", first);
    rb->snprintf(second_text, sizeof(second_text), "%u", second);
    ui_format(text, size, format, first_text, second_text);
}

char *format_rough_duration(char *text, size_t size, uint32_t seconds)
{
    unsigned days = seconds / SECONDS_DAY, hours = seconds / SECONDS_HOUR;
    unsigned minutes = seconds / SECONDS_MINUTE;

    if (days >= 2)
        format_two(text, size, ui_plural(PLAYERINFO_DAYS_HOURS, days),
                   days, hours % 24);
    else if (hours)
        format_two(text, size, ui_tr(PLAYERINFO_HOURS_MINUTES), hours,
                   minutes % 60);
    else if (minutes)
        rb->snprintf(text, size, ui_tr(PLAYERINFO_MINUTES), minutes);
    else
        rb->snprintf(text, size, ui_tr(PLAYERINFO_SECONDS),
                     (unsigned)seconds);
    return text;
}

char *format_volts(char *text, size_t size, int millivolts)
{
    int hundredths = (millivolts + 5) / 10;

    rb->snprintf(text, size, "%d.%02d V", hundredths / 100,
                 hundredths % 100);
    ui_number_signs(text);
    return text;
}

/* ---- dates ---- */

struct moment moment_now(void)
{
    struct moment moment = { 0, 0, 0, 0, 0 };
#if CONFIG_RTC
    const struct tm *tm = rb->get_time();

    /* a clock that was never set is in the past */
    if (tm->tm_year >= 124)
        moment = (struct moment){ tm->tm_year - 100, tm->tm_mon + 1,
                                  tm->tm_mday, tm->tm_hour, tm->tm_min };
#endif
    return moment;
}

bool moment_is_set(const struct moment *moment)
{
    return moment->month >= 1 && moment->month <= 12;
}

char *format_moment(char *text, size_t size, const struct moment *moment)
{
    struct moment now = moment_now();
    char day[4];

    if (!moment_is_set(moment))
        rb->strlcpy(text, "", size);
    else if (now.year == moment->year && now.month == moment->month &&
             now.day == moment->day)
        ui_format_clock(text, size, moment->hour, moment->minute);
    else {
        rb->snprintf(day, sizeof(day), "%d", moment->day);
        ui_format(text, size, ui_tr(PLAYERINFO_DAY_MONTH), day,
                  ui_month(moment->month - 1));
    }
    return text;
}
