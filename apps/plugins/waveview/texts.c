/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "texts.h"
#include "fixedpoint.h"
#include "lib/ui/ui_format.h"
#include "lib/ui/ui_number_signs.h"
#include "lib/ui/ui_texts.h"
#include "plugintexts/waveview.h"

#define SECOND 1000u
#define MINUTE (60 * SECOND)
#define HOUR   (60 * MINUTE)

void text_time(char *text, uint32_t milliseconds, int decimals)
{
    static const int parts[] = { 1000, 100, 10, 1 };
    int length = rb->strlen(ui_format_seconds(text, TEXT_SIZE,
                                              milliseconds / SECOND));

    if (decimals)
        rb->snprintf(text + length, TEXT_SIZE - length, ".%0*d", decimals,
                     (int)(milliseconds % SECOND) / parts[decimals]);
    ui_number_signs(text);
}

void text_level(char *text, int level)
{
    if (level <= 0) {
        rb->strlcpy(text, ui_tr(WAVEVIEW_SILENCE), TEXT_SIZE);
        return;
    }
    /* level / 32768 with 16 bits after the point */
    int tenths = -(fp_decibels(level * 2, 16) * 10 / 65536);
    rb->snprintf(text, TEXT_SIZE, "%s%d.%d dB", tenths > 0 ? "-" : "",
                 tenths / 10, tenths % 10);
    ui_number_signs(text);
}

uint32_t ruler_interval(uint32_t milliseconds, int *decimals)
{
    static const uint32_t intervals[] = {
        1, 2, 5, 10, 20, 50, 100, 200, 500, SECOND, 2 * SECOND, 5 * SECOND,
        10 * SECOND, 15 * SECOND, 30 * SECOND, MINUTE, 2 * MINUTE, 5 * MINUTE,
        10 * MINUTE, 15 * MINUTE, 30 * MINUTE, HOUR, 2 * HOUR, 5 * HOUR,
        10 * HOUR, 50 * HOUR,
    };
    unsigned i = 0;

    while (i < ARRAYLEN(intervals) - 1 && intervals[i] < milliseconds)
        i++;
    *decimals = intervals[i] >= SECOND ? 0 : intervals[i] >= 100 ? 1
                                       : intervals[i] >= 10 ? 2 : 3;
    return MAX(intervals[i], milliseconds);
}
