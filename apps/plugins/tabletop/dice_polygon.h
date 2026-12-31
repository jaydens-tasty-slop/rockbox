/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Filled shapes with straight edges at any angle, which the UI library
 * doesn't have. */
#ifndef DICE_POLYGON_H
#define DICE_POLYGON_H

#include "lib/ui/ui.h"

/* In 1/16 px of the screen */
struct spot { int x, y; };

#define MAX_POLYGON_CORNERS 32

/* The corners go round a shape without dents, either way */
void polygon_fill(const struct spot *corners, int count, ui_color color);

#endif
