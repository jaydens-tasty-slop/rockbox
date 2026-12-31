/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "pages.h"

/* The list draws rows; which cells are being drawn is known here */
static struct cells *drawn;
static bool keys_in_use = !UI_TOUCH;

static int row_count(const struct cells *cells)
{
    return (cells->count + cells->columns - 1) / cells->columns;
}

static void draw_row(struct rect r, int row, bool focused)
{
    int first = row * drawn->columns;

    (void)focused;
    r = rect_inset(r, -ui_metrics.gap, 0);      /* the list's own margin */
    for (int i = 0; i < drawn->columns && first + i < drawn->count; i++) {
        struct rect cell = rect_column(r, i, drawn->columns, drawn->gap);
        int index = first + i;

        ui_target(rect_intersection(cell, drawn->list.area), index + 1);
        drawn->draw_cell(cell, index,
                         index == drawn->selected && keys_in_use);
    }
}

void cells_draw(struct rect r, struct cells *cells)
{
    drawn = cells;
    cells->list.count = row_count(cells);
    cells->list.row_height = cells->cell_height;
    cells->list.draw_row = draw_row;
    cells->list.first_id = 0;
    if (cells->list.area.h == 0)
        cells->list.selected = cells->selected / cells->columns;
    ui_list(r, &cells->list);
}

void cells_select(struct cells *cells, int index)
{
    cells->selected = ui_clamp(index, 0, cells->count - 1);
    ui_list_show(&cells->list, cells->selected / cells->columns);
}

/* How far a direction key goes; 0: it isn't for the cells */
static int key_step(const struct cells *cells, const struct ui_event *event)
{
    int column = cells->selected % cells->columns;
    int rows = event->repeat < 8 ? 1 : event->repeat < 24 ? 2 : 4;

    /* read from the right, the next cell is the one at the left */
    if (event->type == ui_backward_key())
        return column > 0 || cells->left_goes_up ? -1 : 0;
    if (event->type == ui_onward_key())
        return 1;
    switch (event->type) {
    case UI_KEY_UP:
        return -rows * cells->columns;
    case UI_KEY_DOWN:
        return rows * cells->columns;
    default:
        return 0;
    }
}

static bool move(struct cells *cells, int step)
{
    int to = cells->selected + step;

    if (step < 0 && to < 0)
        to = cells->selected % cells->columns;
    cells_select(cells, to);
    return true;
}

bool cells_event(struct cells *cells, const struct ui_event *event)
{
    int step = key_step(cells, event);

    if (event->type == UI_TOUCH_DOWN)
        keys_in_use = false;
    if (step != 0) {
        keys_in_use = true;
        return move(cells, step);
    }
    return ui_list_event(&cells->list, event);
}

int cells_first(const struct cells *cells)
{
    int scroll = ui_anim_value(&cells->list.scroll);

    return scroll / MAX(cells->list.row_height, 1) * cells->columns;
}

int cells_in_view(const struct cells *cells)
{
    int scroll = ui_anim_value(&cells->list.scroll);
    int height = MAX(cells->list.row_height, 1);
    int last_row = (scroll + cells->list.area.h - 1) / height;

    return MIN((last_row + 1) * cells->columns, cells->count) -
           cells_first(cells);
}
