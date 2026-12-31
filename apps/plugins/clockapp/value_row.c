/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "value_row.h"

void row_background(struct rect r, int id)
{
    int radius = ui_metrics.radius;
    struct rect edge = rect_inset(r, 0, radius / 2);

    if (ui_is_pressed(id) || ui_is_focused(id))
        ui_fill_round(r, radius, ui_colors.surface_high);
    if (ui_is_focused(id))
        ui_fill(rect_cut_left(&edge, 2), ui_colors.accent);
}

void value_row(struct rect r, const char *name, const char *value, int id)
{
    ui_target(r, id);
    row_background(r, id);
    ui_list_row(rect_inset(r, ui_metrics.gap, 0), UI_ICON_NONE, name, value);
}
