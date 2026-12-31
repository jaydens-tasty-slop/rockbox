/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The curves of the graph page: their values, one for each column of pixels,
 * worked out a few at a time and kept while the graph is moved. Angles are
 * in radians, as usual for graphs. */
#ifndef CALC_GRAPH_H
#define CALC_GRAPH_H

#include "app.h"

/* The graph is this wide, from its left edge on */
void graph_set_size(int width, int height);

double graph_x(int column);             /* what x and y are at a pixel */
int graph_column(double x);
/* The row for a y, far outside the graph at most */
int graph_row(double y);

/* false: not known (yet), or the function has no value there */
bool graph_value(int function, int column, double *y);
/* The row of that value, as graph_row() has it, kept too */
bool graph_curve_row(int function, int column, int *row);
/* The value exactly, not as kept */
bool graph_value_at(int function, double x, double *y);

/* Forget all values: a function or the scale has changed */
void graph_forget(void);
/* Work out up to `columns` more. false: all are known */
bool graph_work(int columns);

/* Move what is seen; the values that stay in view are kept */
void graph_move(int columns, int rows);
void graph_zoom(double factor);         /* above 1: closer */
/* Move and scale up and down so that the curves fill the height */
void graph_fit(void);
void graph_reset_view(void);

/* The distance between grid lines: 1, 2 or 5 times a power of ten, and at
 * least `pixels` wide */
double graph_grid_step(double units_per_pixel, int pixels);

#endif
