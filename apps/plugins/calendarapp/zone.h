/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The user's time zone: Rockbox knows none, and calendar files often give
 * times in UTC. */
#ifndef CALENDAR_ZONE_H
#define CALENDAR_ZONE_H

#include "item.h"

enum summer_time { SUMMER_NONE, SUMMER_EUROPE, SUMMER_NORTH_AMERICA,
                   SUMMER_CHOICES };

struct zone {
    bool is_set;                /* false: UTC times stay as they are */
    int offset;                 /* minutes ahead of UTC, in winter */
    int summer_time;            /* enum summer_time: an hour more, by the
                                 * rules as they are since 2007 */
};

/* A time in UTC as the user's clock shows it */
struct moment zone_from_utc(const struct zone *zone, struct moment utc);

#endif
