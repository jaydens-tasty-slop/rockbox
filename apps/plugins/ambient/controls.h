/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What slides in over the light or scene when the player is touched, as in
 * Visualizer and Lyrics: its name, the brightness, the colour and the
 * buttons, or with keys what the keys do. */
#ifndef AMBIENT_CONTROLS_H
#define AMBIENT_CONTROLS_H

#include "lib/ui/ui.h"

enum { ID_BRIGHTNESS = 1, ID_COLOR, ID_STYLE, ID_SLEEP, ID_SCENES };

extern struct ui_overlay controls;

void controls_draw(void);
/* true: a finger moved one of the bars */
bool controls_drag(const struct ui_event *event);

#endif
