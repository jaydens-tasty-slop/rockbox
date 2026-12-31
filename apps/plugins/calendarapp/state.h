/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The settings, in the file of the calendar before this one: it had only the
 * first day of the week, and passes over the rest. */
#ifndef CALENDAR_STATE_H
#define CALENDAR_STATE_H

#include "zone.h"

struct settings {
    int first_weekday;          /* 0: Monday */
    int week_numbers;
    int zone_is_set, zone_offset, summer_time;  /* see zone.h */
    int opens_agenda;           /* the agenda was open last */
    int last_day;               /* chosen then: where to begin if the player
                                 * has forgotten the date */
};
extern struct settings settings;

void state_load(void);
/* Writes the file if something changed */
void state_save(void);
struct zone settings_zone(void);

#endif
