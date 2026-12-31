/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Charts drawn with the UI library's shapes: a bar in parts, a bar in a list
 * and a line over time. Nothing in here is about this app. */
#ifndef PLAYERINFO_CHARTS_H
#define PLAYERINFO_CHARTS_H

#include "lib/ui/ui.h"

/* ---- colours ---- */

/* Colours that tell the parts of a whole apart, for light and dark, in an
 * order in which neighbours differ also for the colour-blind. Always with a
 * label beside the colour, never the colour alone. */
#define CHART_COLOR_COUNT 6
ui_color chart_color(int index);
/* Get them ready: before the first chart and after the look changed */
void chart_colors_load(void);
/* The mark that ties a label to its colour */
void chart_swatch(struct rect r, int index);

/* ---- bars ---- */

/* One bar in parts, each in chart_color(its index). A part too small to see
 * gets a sliver. `total`: the length of the whole bar, or 0 for the sum. */
void chart_parts(struct rect r, const uint64_t *values, int count,
                 uint64_t total);
/* A bar as long as value is of max, on nothing: for lists */
void chart_bar(struct rect r, uint64_t value, uint64_t max, ui_color color);

/* ---- a line ---- */

#define CHART_MAX_POINTS 128

struct chart_point { int x, y; };

/* Points in the order of x, as many as you like: when it is full every
 * second one goes, so that the whole range stays in it */
struct chart_series {
    int count;
    struct chart_point points[CHART_MAX_POINTS];
    /* its own */
    int added, keep_every;
};
void chart_series_clear(struct chart_series *series);
void chart_series_add(struct chart_series *series, int x, int y);
/* The lowest and the highest y */
void chart_series_range(const struct chart_series *series, int *min,
                        int *max);

struct chart_line {
    const struct chart_series *series;  /* two points at least */
    int min, max;                       /* y at the bottom and at the top */
    const char *min_label, *max_label;
    const char *start_label, *end_label;/* under the ends of the x axis */
    ui_color color;
};
void chart_line(struct rect r, const struct chart_line *line);

#endif
