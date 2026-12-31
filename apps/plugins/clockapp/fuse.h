/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The timer's fuse: it burns from right to left as the time runs out. */
#ifndef CLOCK_FUSE_H
#define CLOCK_FUSE_H

#include "lib/ui/ui.h"

/* The room it takes, sparks and glow included */
#define FUSE_HEIGHT (UI_SMALL ? 22 : 44)

void fuse_draw(struct rect r, int permille);
void fuse_redraw(struct rect r, int before, int after);

#endif
