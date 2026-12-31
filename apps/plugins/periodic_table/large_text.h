/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Letters larger than any font on the card. */
#ifndef PERIODIC_TABLE_LARGE_TEXT_H
#define PERIODIC_TABLE_LARGE_TEXT_H

#include "lib/ui/ui.h"

/* ASCII text in the UI font, enlarged to the height of r and centred */
void draw_large_text(struct rect r, const char *text, ui_color color);

#endif
