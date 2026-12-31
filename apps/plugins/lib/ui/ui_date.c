/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ui_internal.h"
#include "ui_date.h"
#include "lang.h"

#define NUMBER_TEXT 12

const char *ui_weekday(int weekday)
{
#if UI_SPEECH
    /* Rockbox's voice files don't have them: these are spelled */
    static const char *const spoken[7] = {
        "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"
    };

    if (ui_is_read())
        return spoken[weekday];
#endif
    return ui_tr(LANG_WEEKDAY_SUNDAY + weekday);
}

const char *ui_month(int month)
{
    return ui_tr(LANG_MONTH_JANUARY + month);
}

static const char *number(char text[NUMBER_TEXT], int value)
{
    rb->snprintf(text, NUMBER_TEXT, "%d", value);
    return text;
}

void ui_format_day(char text[UI_DATE_TEXT], const struct tm *day)
{
    char day_number[NUMBER_TEXT];

    ui_format(text, UI_DATE_TEXT, ui_tr(UI_DAY), ui_weekday(day->tm_wday),
              number(day_number, day->tm_mday), ui_month(day->tm_mon));
}

void ui_format_day_year(char text[UI_DATE_TEXT], const struct tm *day)
{
    char day_number[NUMBER_TEXT], year[NUMBER_TEXT];

    ui_format(text, UI_DATE_TEXT, ui_tr(UI_DAY_YEAR),
              ui_weekday(day->tm_wday), number(day_number, day->tm_mday),
              ui_month(day->tm_mon), number(year, day->tm_year + 1900));
}

void ui_format_weekday_day(char text[UI_DATE_TEXT], const struct tm *day)
{
    char day_number[NUMBER_TEXT];

    ui_format(text, UI_DATE_TEXT, ui_tr(UI_WEEKDAY_DAY),
              ui_weekday(day->tm_wday), number(day_number, day->tm_mday));
}

void ui_format_weekday_date(char text[UI_DATE_TEXT], const struct tm *day,
                            const char *date)
{
    ui_format(text, UI_DATE_TEXT, ui_tr(UI_WEEKDAY_DATE),
              ui_weekday(day->tm_wday), date);
}
