/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the views' drawings have in common. */
#ifndef VISUALIZER_PLOT_H
#define VISUALIZER_PLOT_H

#include "lib/ui/ui.h"

/* The height at which a position (0..FULL_POSITION) is shown in area, in
 * 1/16 px */
int plot_height(struct rect area, int position);

/* An upright bar, its ends in 1/16 px and drawn smoothly */
void plot_bar(int x, int width, int top, int bottom, ui_color color);
/* The rows of area that a bar between two heights touches */
struct rect plot_rows(struct rect area, int top, int bottom);

/* The scale's lines across area, and their labels in the gutter beside it */
int plot_gutter(void);
void plot_scale(struct rect area, struct rect gutter);
/* The lines of a frequency scale with their labels: 100, 1k, 10k. Across a
 * plot with the labels in the strip under it, or up it with the labels in the
 * gutter. */
void plot_frequencies_across(struct rect area, struct rect labels);
void plot_frequencies_up(struct rect area, struct rect labels);

/* A line of small text at the top right of a view, and where that is */
struct rect plot_readout_rect(struct rect area);
void plot_readout(struct rect area, const char *text);

/* Rectangles that must be drawn again, joined as they come */
void plot_join(struct rect *joined, struct rect r);

#endif
