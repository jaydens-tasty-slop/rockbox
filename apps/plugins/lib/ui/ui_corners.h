/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Panels with rounded corners, which take the ends of the first and last
 * rows. The library keeps headers, key hints and what is in ui_screen_area()
 * clear of them; these are for what an app puts elsewhere: beside a header's
 * title, in a footer, or on a screen without a header. On a square panel they
 * change nothing and cost nothing. */
#ifndef PLUGIN_UI_CORNERS_H
#define PLUGIN_UI_CORNERS_H

#include "ui_rect.h"
#include "ui_theme.h"

#ifdef HAVE_LCD_ROUNDED_CORNERS

/* So many rows at the top and at the bottom are cut into further than the
 * margin. ui_screen_area() ends above those at the bottom, and a header covers
 * those at the top: a screen without one cuts them off itself. */
int ui_corner_rows(void);
/* r made narrower until a shape with corners of `radius` fits on the glass */
struct rect ui_inside_corners(struct rect r, int radius);
/* The same for a bar of text and small icons, whose upper and lower edges may
 * be cut */
struct rect ui_bar_inside_corners(struct rect bar);
/* A line for something small (a page number, dots) under *area, which is
 * ui_screen_area() or its lower part. It is between the corners and takes
 * nothing of *area; on a square panel it is cut off *area. */
struct rect ui_cut_footer(struct rect *area, int height);
/* A row for buttons or ui_segments(), cut off the bottom of *area. At the
 * bottom of ui_screen_area() it goes down between the corners with touch, as
 * far as the outer buttons' own round corners fit on the glass. */
struct rect ui_cut_buttons(struct rect *area);
/* The strip of ui_key_hint(), to work a layout out without drawing it. It goes
 * down to the panel's edge. */
struct rect ui_cut_key_hint(struct rect *area);

#else

static inline int ui_corner_rows(void)
{
    return 0;
}

static inline struct rect ui_inside_corners(struct rect r, int radius)
{
    (void)radius;
    return r;
}

static inline struct rect ui_bar_inside_corners(struct rect bar)
{
    return bar;
}

static inline struct rect ui_cut_footer(struct rect *area, int height)
{
    return rect_cut_bottom(area, height);
}

static inline struct rect ui_cut_buttons(struct rect *area)
{
    return rect_cut_bottom(area, ui_metrics.button);
}

static inline struct rect ui_cut_key_hint(struct rect *area)
{
    return rect_cut_bottom(area, ui_metrics.hint);
}

#endif

#endif
