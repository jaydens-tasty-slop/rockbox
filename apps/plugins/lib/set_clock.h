/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Is the player's clock set, and where to begin when setting it. This needs no
 * screen, so what an app works out without one can use it too, also in its
 * tests on a PC. */
#ifndef LIB_SET_CLOCK_H
#define LIB_SET_CLOCK_H

#include "plugin.h"

/* A player that never knew the time, or has lost it, is before the first */
#define CLOCK_FIRST_YEAR 2025
#define CLOCK_LAST_YEAR  2099

static inline bool clock_is_set(const struct tm *time)
{
    return time->tm_year + 1900 >= CLOCK_FIRST_YEAR;
}

/* When this was built: the nearest to the present that such a player knows */
struct tm build_time(void);
int build_year(void);            /* the year alone, for less code */

#endif
