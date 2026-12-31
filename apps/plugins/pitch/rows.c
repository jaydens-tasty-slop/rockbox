/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "rows.h"

static int row_of(const struct key_row *rows, int count, int id)
{
    int row = 0;

    while (row + 1 < count && id >= rows[row + 1].first)
        row++;
    return row;
}

bool rows_event(const struct key_row *rows, int count,
                const struct ui_event *event)
{
    int row = row_of(rows, count, ui_focus());

    if (event->type == ui_onward_key())
        row++;
    else if (event->type == ui_backward_key())
        row--;
    else
        return false;
    if (ui_focus_can_move(event->type) || row < 0)
        return false;
    if (event->repeat == 0 && row < count)
        ui_set_focus_only(rows[row].start);
    return true;
}
