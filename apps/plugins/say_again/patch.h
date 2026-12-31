/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Flat patches with smooth edges, for what lies on a surface: eyes, a belly,
 * a rug. Points are in 1/16 px. */
#ifndef SAY_AGAIN_PATCH_H
#define SAY_AGAIN_PATCH_H

#include "space.h"

/* A patch without dents: a line across it enters once and leaves once.
 * `points` go round it, either way. */
void patch_fill(const struct spot *points, int count, ui_color color,
                int opacity);
/* A short piece of an outline: quicker than ui_line_sub(), with square ends */
void patch_line(struct spot from, struct spot to, int thickness,
                ui_color color);
/* A line through the points, with round ends */
void patch_stroke(const struct spot *points, int count, int thickness,
                  ui_color color);
struct rect patch_bounds(const struct spot *points, int count);

#endif
