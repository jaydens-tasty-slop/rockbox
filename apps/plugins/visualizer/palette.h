/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The user's set of colours, for how loud something is and for telling two
 * things apart. */
#ifndef VISUALIZER_PALETTE_H
#define VISUALIZER_PALETTE_H

#include "lib/ui/ui.h"

/* After the settings or the appearance changed */
void palette_load(void);

/* From the background's colour at 0 to the brightest at FULL_POSITION */
ui_color palette_heat(int position);
/* The same without the part that is hard to tell from the background */
ui_color palette_bar(int position);
/* The left channel's or the first thing's, and the other's */
ui_color palette_first(void);
ui_color palette_second(void);

#endif
