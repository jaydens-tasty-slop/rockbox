/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "numbers.h"
#include "lang.h"
#include "lib/ui/ui_format.h"
#include "lib/ui/ui_number_signs.h"
#include "lib/ui/ui_texts.h"
#include "plugintexts/filetools.h"

char *format_number(char *text, size_t size, unsigned number)
{
    if (number >= 1000000)
        rb->snprintf(text, size, "%u,%03u,%03u", number / 1000000,
                     number / 1000 % 1000, number % 1000);
    else if (number >= 1000)
        rb->snprintf(text, size, "%u,%03u", number / 1000, number % 1000);
    else
        rb->snprintf(text, size, "%u", number);
    ui_number_signs(text);
    return text;
}

char *format_amount(char *text, size_t size, unsigned count, int plural)
{
    char number[16];

    rb->snprintf(text, size, ui_plural(plural, count),
                 format_number(number, sizeof(number), count));
    return text;
}

char *format_file_time(char *text, size_t size, time_t time)
{
    char day[4], year[8], clock[24];
    struct tm tm;

    rb->gmtime_r(&time, &tm);
    ui_format_clock(clock, sizeof(clock), tm.tm_hour, tm.tm_min);
    rb->snprintf(day, sizeof(day), "%d", tm.tm_mday);
    rb->snprintf(year, sizeof(year), "%d", tm.tm_year + 1900);
    ui_format(text, size, ui_tr(FILES_DATE_AND_TIME), day,
              ui_tr(LANG_MONTH_JANUARY + (unsigned)tm.tm_mon % 12), year,
              clock);
    return text;
}
