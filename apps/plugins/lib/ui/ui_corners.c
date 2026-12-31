/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ui_internal.h"

#ifdef HAVE_LCD_ROUNDED_CORNERS

/* How far in from the side a shape has to start that has corners of `radius`
 * and is `depth` below the panel's top edge, or above the bottom one. A round
 * corner fits in a larger one if its centre is no further from the larger
 * one's than the difference of the two radii. */
static int corner_inset(int depth, int radius)
{
    int reach = LCD_CORNER_RADIUS - radius;
    int up = reach - MAX(depth, 0);

    return up > 0 ? reach - ui_square_root(reach * reach - up * up) : 0;
}

int ui_corner_rows(void)
{
    /* a card's own corners leave the last few pixels free */
    const int free_width = ui_metrics.margin + 2;
    static int rows, rows_for;

    if (rows_for == free_width)
        return rows;
    rows_for = free_width;
    for (rows = 0; corner_inset(rows, 0) > free_width; rows++)
        ;
    return rows;
}

struct rect ui_inside_corners(struct rect r, int radius)
{
    int depth = MIN(r.y, LCD_HEIGHT - rect_bottom(r));
    int inset = corner_inset(depth, radius);

    rect_cut_left(&r, MAX(inset - r.x, 0));
    rect_cut_right(&r, MAX(inset - (LCD_WIDTH - rect_right(r)), 0));
    return r;
}

struct rect ui_bar_inside_corners(struct rect bar)
{
    int height = ui_metrics.text * 2 / 3;       /* of a capital letter */
    struct rect middle = ui_inside_corners(rect_centered(bar, bar.w, height),
                                           0);

    bar.x = middle.x;
    bar.w = middle.w;
    return bar;
}

struct rect ui_cut_footer(struct rect *area, int height)
{
    struct rect footer = { area->x, LCD_HEIGHT - ui_corner_rows(), area->w,
                           ui_corner_rows() };

    (void)height;
    return ui_bar_inside_corners(footer);
}

/* How near the panel's bottom edge a row of buttons may end that starts `x`
 * from its side */
static int lowest_buttons(int x)
{
    int radius = ui_button_radius(ui_metrics.button), depth = 0;

    while (corner_inset(depth, radius) >= MAX(x, 1))
        depth++;
    return depth;
}

struct rect ui_cut_buttons(struct rect *area)
{
    int bottom = rect_bottom(ui_screen_area());

    /* with keys their hints are down there */
    if (UI_TOUCH && rect_bottom(*area) == bottom)
        area->h += MAX(LCD_HEIGHT - lowest_buttons(area->x) - bottom, 0);
    return rect_cut_bottom(area, ui_metrics.button);
}

struct rect ui_cut_key_hint(struct rect *area)
{
    /* what ui_screen_area() left out */
    int below = MIN(LCD_HEIGHT - rect_bottom(*area), ui_corner_rows());
    struct rect strip = rect_cut_bottom(area,
                                        MAX(ui_metrics.hint - below, 0));

    strip.h += below;
    return strip;
}

#endif
