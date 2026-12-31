/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "set_clock.h"

/* "Dec 17 2026" */
static const char date[] = __DATE__;

int build_year(void)
{
    return rb->atoi(date + 7);
}

struct tm build_time(void)
{
    static const char time[] = __TIME__;        /* "22:47:36" */
    static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    struct tm built = {
        .tm_mday = rb->atoi(date + 4), .tm_year = build_year() - 1900,
        .tm_hour = rb->atoi(time), .tm_min = rb->atoi(time + 3),
    };

    for (int month = 0; month < 12; month++)
        if (!rb->strncmp(date, months + 3 * month, 3))
            built.tm_mon = month;
    return built;
}
