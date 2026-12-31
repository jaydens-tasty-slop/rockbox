/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A small clock over the light or scene. It moves a little every minute, so
 * that it doesn't mark the screen. */
#ifndef AMBIENT_SMALL_CLOCK_H
#define AMBIENT_SMALL_CLOCK_H

#include "lib/ui/ui.h"

/* When it may have changed; asks for what has to be drawn again */
void small_clock_poll(void);
void small_clock_draw(ui_color color, ui_color shadow);

#endif
