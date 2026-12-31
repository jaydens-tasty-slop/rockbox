/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the colours mean. */
#include "app.h"

static void draw_category_row(struct rect r, int index, bool focused)
{
    int size = ui_metrics.text;

    (void)focused;
    ui_fill_round(rect_centered(rect_cut_left(&r, size), size, size),
                  size / 4, swatch_of(index));
    rect_cut_left(&r, ui_metrics.gap);
    ui_text(r, category_name(index), ui_colors.text, UI_LEFT);
}

static struct ui_list category_list = {
    .count = CATEGORY_COUNT, .draw_row = draw_category_row,
};

static void colors_draw(void)
{
    struct rect area = ui_screen_area();

    category_list.row_height = ui_metrics.text + (UI_SMALL ? 2 : 6);
    ui_header(&area, ui_tr(PERIODIC_COLOURS), false);
    rect_cut_top(&area, ui_metrics.gap / 2);
    ui_list(area, &category_list);
}

static bool colors_event(const struct ui_event *event)
{
    return ui_list_event(&category_list, event);
}

const struct ui_screen colors_screen = {
    .name = "colors", .draw = colors_draw, .event = colors_event,
};
