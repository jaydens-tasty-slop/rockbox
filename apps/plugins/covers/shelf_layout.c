/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "shelf_layout.h"

#define SMALLEST_PERCENT 75     /* of a picture beside two lines */

struct shelf_layout shelf_lay_out(struct rect area, int side, int text,
                                  int bar_height)
{
    struct shelf_layout layout = { .lines = 2 };

    if (area.h - 2 * text < side * SMALLEST_PERCENT / 100)
        layout.lines = 1;
    if (area.h < side + layout.lines * text + bar_height)
        bar_height = 0;
    layout.side = MAX(MIN(side, area.h - layout.lines * text), 0);

    int room = MAX(area.h - layout.side - layout.lines * text - bar_height, 0);
    rect_cut_top(&area, room / 3);
    layout.stage = rect_cut_top(&area, layout.side);
    rect_cut_top(&area, room / 4);
    layout.texts = rect_cut_top(&area, layout.lines * text);
    rect_cut_top(&area, room / 8);
    layout.bar = rect_cut_top(&area, bar_height);
    return layout;
}
