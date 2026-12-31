/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A list of what is known about something: labels and values, and rows that
 * do more. There is one, for the screen that shows; a screen fills it when
 * it is entered. A tap on a value shows all of it. */
#ifndef FILETOOLS_FACTS_H
#define FILETOOLS_FACTS_H

#include "lib/ui/ui.h"

void facts_clear(void);
/* The label must stay; the value is copied. Nothing is added for a value
 * that is NULL or empty. */
void facts_add(const char *label, const char *value);
/* A row that does something: `action` comes back when it is chosen, 1 on */
void facts_add_action(const char *label, const char *value, int action);
/* From the top again, for another thing. Filling it anew keeps its place. */
void facts_show_top(void);

/* A screen for one of them, the first being 0 */
void facts_show_value(int index);

void facts_draw(struct rect r);
/* What Select does with the row that has the focus, for ui_key_hint() */
const char *facts_hint(void);
/* true: it was for the list. *action is the row's, or 0. */
bool facts_event(const struct ui_event *event, int *action);

#endif
