/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Rectangles, and laying a screen out by cutting them up.
 *
 * A screen starts with the area it may use and cuts strips off it; what is
 * left is the space for the rest. No coordinates are worked out by hand:
 *
 *     struct rect area    = ui_screen_area();
 *     struct rect header  = rect_cut_top(&area, ui_metrics.header);
 *     struct rect buttons = rect_cut_bottom(&area, ui_metrics.button);
 *     for (int i = 0; i < 2; i++)
 *         ui_button(rect_column(buttons, i, 2, ui_metrics.gap), ...);
 */
#ifndef PLUGIN_UI_RECT_H
#define PLUGIN_UI_RECT_H

#include "plugin.h"

struct rect { int x, y, w, h; };

static inline int rect_right(struct rect r)  { return r.x + r.w; }
static inline int rect_bottom(struct rect r) { return r.y + r.h; }
static inline int rect_mid_x(struct rect r)  { return r.x + r.w / 2; }
static inline int rect_mid_y(struct rect r)  { return r.y + r.h / 2; }
static inline bool rect_is_empty(struct rect r) { return r.w <= 0 || r.h <= 0; }

/* Take a strip off one side of *area and return it. A strip is never larger
 * than what is left. Left and right are for a language read from the left:
 * ui_mirror.h. */
struct rect rect_cut_top(struct rect *area, int height);
struct rect rect_cut_bottom(struct rect *area, int height);
struct rect rect_cut_left(struct rect *area, int width);
struct rect rect_cut_right(struct rect *area, int width);

/* Smaller by dx on the left and right and dy above and below */
struct rect rect_inset(struct rect r, int dx, int dy);
struct rect rect_offset(struct rect r, int dx, int dy);
/* A w x h rectangle in the middle of r */
struct rect rect_centered(struct rect r, int w, int h);

/* Part `index` of `count` equal parts with `gap` between them. The parts
 * fill r exactly: rounding goes to the first ones. */
struct rect rect_column(struct rect r, int index, int count, int gap);
struct rect rect_row(struct rect r, int index, int count, int gap);
/* The cell of a grid */
struct rect rect_cell(struct rect r, int column, int columns,
                      int row, int rows, int gap);

bool rect_contains(struct rect r, int x, int y);
bool rect_overlaps(struct rect a, struct rect b);
struct rect rect_union(struct rect a, struct rect b);
struct rect rect_intersection(struct rect a, struct rect b);

#endif
