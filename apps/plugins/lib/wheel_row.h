/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Wheels side by side that make up one value, such as a time. Their ids
 * follow each other. */
#ifndef LIB_WHEEL_ROW_H
#define LIB_WHEEL_ROW_H

#include "lib/ui/ui.h"

/* All screens with wheels use these. Each sets up the ones it needs when it
 * opens, from the first one on, so two that do can't be open at once. One that
 * can come up over another, as Clock's for a new timer, has the ones from
 * WHEELS_ON_TOP on. */
#define WHEELS_ON_TOP 6
#define MOST_WHEELS   9
extern struct ui_wheel wheels[MOST_WHEELS];

/* min to max, stopping at the ends */
void wheel_set_up(int index, int id, int min, int max);
/* 00 to max and round again, for the parts of a time */
void wheel_set_up_digits(int index, int id, int max);

/* The wheels get room by how long their values are. `separator`: digits to
 * put between them (":"), or NULL. */
void wheel_row_draw(struct rect r, struct ui_wheel *wheels, int count,
                    const char *separator);
/* true: a value may have changed */
bool wheel_row_event(struct ui_wheel *wheels, int count,
                     const struct ui_event *event);

/* On a screen of wheels Up and Down turn them. ui_onward_key() goes through
 * everything else, first_id to last_id and round again; ui_backward_key() goes
 * back that way, and from the first one leaves the screen. */
bool step_through_fields(const struct ui_event *event, int first_id,
                         int last_id);

/* Select, with the focus on a wheel or on nothing: the value is right */
bool is_select_on_wheel(const struct ui_event *event, int last_wheel_id);

/* What a screen of wheels is for, "Start" or "Set": a button by touch, and with
 * keys the bottom row. Cut off the bottom of *area. */
enum { ID_WHEELS_DONE = 900 };
void wheels_done_draw(struct rect *area, const char *label,
                      enum ui_button_style style);
/* true: it was chosen, one way or the other */
bool wheels_done_event(const struct ui_event *event, int last_wheel_id);

#endif
