/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The quick way: every letter that albums begin with, or every year. */
#include "pages.h"
#include "maker.h"

static void draw_cell(struct rect r, int index, bool is_selected);
static struct cells cells = { .gap = UI_SMALL ? 4 : 8, .draw_cell = draw_cell };

static void draw_cell(struct rect r, int index, bool is_selected)
{
    bool is_marked = is_selected || ui_is_pressed(index + 1);

    r = rect_inset(r, 0, ui_metrics.gap / 4);
    ui_fill_round(r, ui_metrics.radius,
                  is_marked ? ui_colors.accent : ui_colors.surface);
    ui_text(r, mark_text(album_marks(order_now())[index].label),
            is_marked ? ui_colors.on_accent : ui_colors.text, UI_CENTER);
}

static void letters_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(order_now() == BY_YEAR ? LANG_ID3_YEAR
                                                  : COVERS_LETTER), false);
    ui_key_hint_if_room(&area, ui_tr(COVERS_GO_THERE));
    cells_draw(area, &cells);
}

static bool go_to(int index)
{
    set_place(album_marks(order_now())[index].position);
    ui_pop();
    return true;
}

static bool letters_event(const struct ui_event *event)
{
    if (event->type == UI_ACTIVATE)
        return go_to(event->target - 1);
    if (event->type == UI_KEY_SELECT)
        return go_to(cells.selected);
    return cells_event(&cells, event) || menu_event(event);
}

static int widest_label(void)
{
    int widest = ui_text_width("W");

    for (int i = 0; i < album_mark_count(order_now()); i++)
        widest = MAX(widest, ui_text_width(mark_text(
                         album_marks(order_now())[i].label)));
    return widest;
}

void letters_open(void)
{
    static const struct ui_screen screen = {
        .name = "letters", .draw = letters_draw, .event = letters_event,
    };
    int widest = widest_label();

    maker_pause(false);
    cells.list.area.h = 0;              /* it opens at the present letter */
    cells.count = album_mark_count(order_now());
    cells.columns = MAX((LCD_WIDTH - 2 * ui_metrics.margin) /
                        (MAX(widest, ui_metrics.target) + ui_metrics.gap),
                        2);
    cells.cell_height = MAX(ui_metrics.text * 3 / 2, ui_metrics.target);
    cells.selected = album_mark_at(order_now(), place());
    ui_push(&screen);
}
