/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "layout.h"

static void lay_out_controls(struct layout *layout, struct rect row)
{
    int side = row.h * 5 / 6;           /* of the two beside the shutter */
    struct rect left = rect_cut_left(&row, row.w * 3 / 10);
    struct rect right = rect_cut_right(&row, left.w);

    layout->shutter = rect_centered(row, row.h, row.h);
    layout->gallery = rect_centered(left, side, side);
    layout->extra = rect_centered(right, side, side);
}

struct layout lay_out(int width, int height)
{
    struct rect area = ui_screen_area();
    int controls = UI_SMALL ? 34 : area.w * 28 / 100;
    int modes = UI_TOUCH ? MAX(ui_metrics.text + 14, 32)
                         : ui_metrics.text + 4;
    int wanted = LCD_WIDTH * height / width, room;
    int under = LCD_HEIGHT - rect_bottom(area);
    struct layout layout;

    layout.header = rect_cut_top(&area, ui_metrics.header);
    /* for the whole picture the round controls may go further down, between
     * the display's round corners */
    room = area.h - controls - ui_metrics.gap - modes;
    area.h += ui_clamp(wanted - room, 0, MAX(under - ui_metrics.gap, 0));
    lay_out_controls(&layout, rect_cut_bottom(&area, controls));
    rect_cut_bottom(&area, ui_metrics.gap);
    layout.modes = rect_cut_bottom(&area, modes);
    layout.modes = rect_centered(layout.modes, area.w * 3 / 4, modes);

    /* the camera writes whole rows. A tall picture is cut off, not made
     * narrower. */
    area.x = 0;
    area.w = LCD_WIDTH;
    layout.picture = rect_centered(area, area.w,
                                   MIN(area.h, area.w * height / width));
    return layout;
}
