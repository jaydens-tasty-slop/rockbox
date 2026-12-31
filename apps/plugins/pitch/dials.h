/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The dials for the speed and the pitch: a number over a ruler each. */
#ifndef PITCH_DIALS_H
#define PITCH_DIALS_H

#include "lib/ui/ui.h"

/* A large screen with keys has the texts of a wide one, but a large font may
 * leave no room for them */
#define HAS_NARROW_ROWS (UI_TIGHT || ui_has_large_font())

enum dial_name { DIAL_SPEED, DIAL_PITCH };

/* A dial's value is in hundredths of a percent, or in cents */
bool is_in_cents(enum dial_name dial);
int dial_value(enum dial_name dial);
void set_dial(enum dial_name dial, int value);
/* One step up or down, a large one while a key or button is held */
void step_dial(enum dial_name dial, int direction, bool is_held);
/* The user's units or steps are other ones */
void set_units(void);

/* The speed and pitch have changed: both, as one may move the other */
void move_rulers(void);
/* -1, 1, or 0: no longer. The rulers follow a nudge too, there and back. */
void hold_nudge(int direction);
/* true: a finger moved a ruler */
bool turn_with_finger(const struct ui_event *event);

/* By touch its buttons are targets too: id + 1 is less, id + 2 more */
void draw_dial(struct rect card, enum dial_name dial, int id);

#endif
