/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The time zones there are to choose from. */
#ifndef AUTHENTICATOR_ZONES_H
#define AUTHENTICATOR_ZONES_H

#include "plugin.h"

struct zone {
    int16_t minutes;            /* the zone's clock less UTC */
    const char *names;          /* of its times, or NULL */
    const char *first_name;     /* where there is no room for both */
};

#define ZONE_COUNT 40
extern const struct zone zones[ZONE_COUNT];

/* "UTC+5:45", for any number of seconds */
#define ZONE_TEXT 16
void format_zone(char text[ZONE_TEXT], int32_t seconds);
/* -1: it isn't one of them */
int zone_index(int32_t seconds);
/* The older version, otp.c, added the minutes of a zone west of UTC where it
 * had to take them off: UTC-9:30 was saved as UTC-8:30. The index of the zone
 * that was chosen if this may be such a one, else -1. */
int zone_meant_by_old(int32_t seconds);

#endif
