/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The one screen: a view, over the whole of it, and the controls. */
#ifndef VISUALIZER_SHOW_H
#define VISUALIZER_SHOW_H

#include "lib/ui/ui.h"

extern struct ui_screen show_screen;

/* Before the screen comes up: the library looks at keep_awake then */
void show_apply_options(void);

#endif
