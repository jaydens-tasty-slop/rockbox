/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A row that shows a setting and its value, outside a list. */
#ifndef CLOCK_VALUE_ROW_H
#define CLOCK_VALUE_ROW_H

#include "lib/ui/ui.h"

void value_row(struct rect r, const char *name, const char *value, int id);
/* What shows that a row is pressed or has the focus, as in a list */
void row_background(struct rect r, int id);

#endif
