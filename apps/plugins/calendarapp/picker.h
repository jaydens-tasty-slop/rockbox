/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A screen to choose a value with wheels: a date, a time or a time zone. */
#ifndef CALENDAR_PICKER_H
#define CALENDAR_PICKER_H

#include "lib/ui/ui.h"
#include "texts.h"

#define PICKER_WHEELS 3

struct picker {
    const char *title;
    struct ui_wheel wheels[PICKER_WHEELS];
    int count;
    /* A value that isn't on the wheels, such as "All day". Only times have one:
     * NULL for a date */
    const char *without;
    bool is_without;
    const char *note;                   /* below, or NULL */
    void (*done)(void);
    /* A line about the value, such as its weekday; may set limits. Or NULL */
    void (*changed)(char text[DATE_TEXT]);
};

/* There is one at a time, and the caller fills it */
extern struct picker picker;
void picker_clear(void);
/* min to max. `wraps`: round and round, as the parts of a time do */
void picker_add_wheel(int min, int max, int value, bool wraps);
void picker_open(void);
/* The value isn't the one it was opened with */
bool picker_has_changed(void);

/* A date from the start of first_year to 2099 */
void pick_date(const char *title, int day, int first_year,
               void (*done)(int day));

#endif
