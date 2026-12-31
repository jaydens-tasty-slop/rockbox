/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The battery now, over the last two hours, and in the last battery test
 * (Battery bench's log). */
#ifndef PLAYERINFO_BATTERY_H
#define PLAYERINFO_BATTERY_H

#include "charts.h"

enum battery_state { BATTERY_IN_USE, BATTERY_CHARGING, BATTERY_PLUGGED_IN };

struct battery_reading {
    int percent;                /* -1: not known; so for the others */
    int millivolts;
    int minutes_left;
    enum battery_state state;
};
struct battery_reading battery_read(void);
bool battery_is_low(const struct battery_reading *reading);
/* "Charging", "7 h 20 min left"... */
#define BATTERY_TEXT 48                 /* room for it */
char *battery_describe(char *text, size_t size,
                       const struct battery_reading *reading);

/* Rockbox keeps a voltage for each minute of the last two hours: x is
 * minutes before now (negative), y is millivolts */
void battery_history(struct chart_series *series);

/* ---- the log of a battery test ---- */

struct battery_log {
    uint32_t seconds;           /* from the test's first line to its last */
    int first_percent, last_percent;
    int last_millivolts;
};

bool battery_log_exists(void);
/* Read the last test in the log: x is seconds, y is percent */
bool battery_log_start(struct battery_log *log, struct chart_series *series);
bool battery_log_step(void);    /* false: finished */
void battery_log_stop(void);
int battery_log_progress(void); /* 0..1000 */

#endif
