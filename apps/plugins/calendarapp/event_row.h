/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Events in lists, and the other rows of Calendar's lists. */
#ifndef CALENDAR_EVENT_ROW_H
#define CALENDAR_EVENT_ROW_H

#include "lib/ui/ui.h"
#include "store.h"

/* The colour of the calendar an event is from: its bar and its dots */
ui_color source_color(int source);
void source_colors_tell(void);          /* at the start: ui_use_colors() */

/* A row of two lines */
int two_line_height(void);
void two_line_row(struct rect r, const char *title, const char *detail,
                  ui_color title_color);

/* The event with its times under its title */
void event_row(struct rect r, const struct occurrence *occurrence);
/* In one line, with only the time it begins */
void event_line(struct rect r, const struct occurrence *occurrence);

/* A setting and its value, outside a list */
void value_row(struct rect r, const char *name, const char *value, int id);

#endif
