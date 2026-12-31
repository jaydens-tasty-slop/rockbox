/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A colour for each kind of element. */
#ifndef PERIODIC_TABLE_COLORS_H
#define PERIODIC_TABLE_COLORS_H

#include "elements.h"
#include "lib/ui/ui.h"

const char *category_name(enum category category);
ui_color category_color(enum category category);

/* Behind text: a tint that the text colour reads on in every look */
ui_color tint_of(enum category category);
/* In the overview and the list of colours */
ui_color swatch_of(enum category category);
/* With a palette: these are the colours on the screen from now on */
void share_colors(void);

#endif
