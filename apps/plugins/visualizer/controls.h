/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What slides in over the view when the player is touched: the view's name,
 * what is playing and the buttons, or with keys what the keys do. */
#ifndef VISUALIZER_CONTROLS_H
#define VISUALIZER_CONTROLS_H

#include "lib/ui/ui.h"

enum { ID_STYLE = 1, ID_FREEZE };

extern struct ui_overlay controls;

/* The first time with a hint, in place of the artist */
void controls_show(void);
void controls_draw(bool frozen);

#endif
