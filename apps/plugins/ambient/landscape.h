/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Dark hills along the bottom of a scene, with fir trees on them. */
#ifndef AMBIENT_LANDSCAPE_H
#define AMBIENT_LANDSCAPE_H

#include "lib/ui/ui.h"

struct hills {
    int16_t base;               /* the middle height's y, in pixels */
    int16_t rise;               /* the tops are this much higher */
    int16_t phase;              /* another value is another range of hills */
    ui_color color;
    int8_t trees;               /* 0: none */
    ui_color tree_color;
};

/* No part of the hills or the trees is above this */
int hills_top(const struct hills *hills);
void hills_draw(const struct hills *hills);

#endif
