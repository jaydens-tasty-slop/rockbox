/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Numbers and letters at any height, also where no font is small enough.
 * Sudoku uses this too. */
#ifndef PUZZLE_LETTERING_H
#define PUZZLE_LETTERING_H

#include "plugin.h"
#include "lib/ui/ui.h"

/* `height` is a capital's, and y its top; x is the left, middle or right */
void lettering(int x, int y, int height, const char *text, ui_color color,
               enum ui_align align);
int lettering_width(int height, const char *text);

#endif
