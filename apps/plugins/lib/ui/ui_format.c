/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ui_format.h"
#include "ui_number_signs.h"
#include "ui_texts.h"
#include "plugintexts/ui.h"

char *ui_format_seconds(char *text, size_t size, int seconds)
{
    int minutes = seconds / 60;

    if (seconds >= UI_AN_HOUR)
        rb->snprintf(text, size, "%d:%02d:%02d", minutes / 60, minutes % 60,
                     seconds % 60);
    else
        rb->snprintf(text, size, "%d:%02d", minutes, seconds % 60);
    return text;
}

int ui_clock_hour(int hour)
{
#if CONFIG_RTC
    if (rb->global_settings->timeformat)
        return (hour + 11) % 12 + 1;
#endif
    return hour;
}

const char *ui_format_clock_split(char *text, size_t size, int hour,
                                  int minute)
{
#if CONFIG_RTC
    if (rb->global_settings->timeformat) {
        rb->snprintf(text, size, "%d:%02d", ui_clock_hour(hour), minute);
        return ui_tr(hour < 12 ? UI_AM : UI_PM);
    }
#endif
    rb->snprintf(text, size, "%02d:%02d", hour, minute);
    return "";
}

char *ui_format_clock(char *text, size_t size, int hour, int minute)
{
    char time[8];
    const char *half = ui_format_clock_split(time, sizeof(time), hour, minute);

    if (half[0])
        ui_format(text, size, ui_tr(UI_TIME_HALF), time, half);
    else
        rb->strlcpy(text, time, size);
    return text;
}

const char *ui_format_bytes_split(char *text, size_t size, uint64_t bytes)
{
    static const char *const units[] = { "", "KB", "MB", "GB", "TB" };
    unsigned unit = 0;
    uint64_t tenths = bytes * 10;

    while (tenths >= 10 * 1000 && unit < ARRAYLEN(units) - 1) {
        tenths = (tenths + 512) / 1024;
        unit++;
    }
    if (unit >= 2 && tenths < 1000 && tenths % 10 != 0)
        rb->snprintf(text, size, "%d.%d", (int)tenths / 10,
                     (int)tenths % 10);
    else
        rb->snprintf(text, size, "%d", (int)(tenths / 10));
    ui_number_signs(text);
    return unit ? units[unit] : ui_plural(UI_BYTES, (unsigned)bytes);
}

char *ui_format_bytes(char *text, size_t size, uint64_t bytes)
{
    char digits[12];
    const char *unit = ui_format_bytes_split(digits, sizeof(digits), bytes);

    ui_format(text, size, "{1} {2}", digits, unit);
    return text;
}
