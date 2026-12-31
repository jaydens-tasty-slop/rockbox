/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "plugin.h"
#include "sea_draw.h"

/* Round at the ship's ends, straight between. Row 0 of a board is at the
 * bottom, so an upright ship starts there. */
void draw_hull(struct rect square, int index, struct ship ship, int i,
               ui_color color)
{
    bool first = i == 0, last = i == ship_lengths[index] - 1;
    int half = square.w / 2, radius = square.w * 3 / 8;
    int x = rect_mid_x(square), y = rect_mid_y(square);
    struct rect hull = square;

    if (ship.upright)
    {
        hull.x = x - radius;
        hull.w = 2 * radius + 1;
        if (last)
            hull.y += half;
        if (first || last)
            hull.h -= half;
    }
    else
    {
        hull.y = y - radius;
        hull.h = 2 * radius + 1;
        if (first)
            hull.x += half;
        if (first || last)
            hull.w -= half;
    }
    if (first || last)
        ui_circle(x, y, radius, color);
    ui_fill(hull, color);
}

void draw_hit(struct rect square)
{
    int arm = square.w / 4, thickness = MAX(2, square.w / 9);
    int x = rect_mid_x(square), y = rect_mid_y(square);

    ui_line(x - arm, y - arm, x + arm, y + arm, thickness, ui_colors.negative);
    ui_line(x - arm, y + arm, x + arm, y - arm, thickness, ui_colors.negative);
}

void draw_miss(struct rect square)
{
    ui_ring(rect_mid_x(square), rect_mid_y(square), MAX(2, square.w / 6), 1,
            ui_colors.text_dim);
}

void draw_fleet_state(struct rect r, const bool *sunk)
{
    int squares = SHIPS - 1, unit, x;

    for (int i = 0; i < SHIPS; i++)
        squares += ship_lengths[i];
    unit = r.w / squares;
    x = r.x + (r.w - unit * squares) / 2;
    for (int i = 0; i < SHIPS; i++)
    {
        int length = ship_lengths[i] * unit, height = MIN(r.h, unit);
        struct rect ship = { x, rect_mid_y(r) - height / 2, length, height };
        ui_fill_round(ship, height / 2,
                      sunk[i] ? ui_colors.outline : ui_colors.text);
        if (sunk[i])
            ui_line(ship.x, rect_mid_y(r), rect_right(ship), rect_mid_y(r), 2,
                    ui_colors.negative);
        x += length + unit;
    }
}
