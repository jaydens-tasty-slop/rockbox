/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The two things a tool's screen can do: buttons by touch, and with keys
 * Select and Right, which the bottom row names. */
#ifndef CLOCK_ACTION_BAR_H
#define CLOCK_ACTION_BAR_H

#include "lib/ui/ui.h"

struct action {
    ui_text_id label;
    enum ui_button_style style;
    void (*run)(void);
};

struct action_bar { struct action main, second; };

/* Cut off the bottom of *area */
void action_bar_draw(struct rect *area, const struct action_bar *bar);
/* true: it was one of the two, and it has been done */
bool action_bar_event(const struct action_bar *bar,
                      const struct ui_event *event);

#endif
