/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What was worked out before. A row gives its result to the expression;
 * held, it is taken back whole to change it. */
#include "app.h"
#include "display.h"
#include "number.h"

enum { ID_CLEAR = ID_OWN };

/* With keys there is no button in the header: a last row clears */
#define CLEAR_ROWS (UI_TOUCH ? 0 : 1)

static void draw_row(struct rect r, int index, bool focused)
{
    const struct history_entry *entry;
    char text[NUMBER_TEXT_SIZE];

    (void)focused;
    if (index == state.history.count) {
        ui_list_row(r, UI_ICON_TRASH, ui_tr(CALC_CLEAR_HISTORY), NULL);
        return;
    }
    entry = history_get(&state.history, index);
    number_format(text, entry->value, NUMBER_SHOWN_DIGITS);
    number_group(text);

    ui_fill((struct rect){ r.x, rect_bottom(r) - 1, r.w, 1 },
            ui_colors.surface_high);
    r = rect_inset(r, 0, ui_metrics.gap / 2);
    bool mirrored = ui_mirror_pause();  /* as on the display */
    expression_draw(rect_row(r, 0, 2, 0), entry->tokens, EXPRESSION_NO_CURSOR,
                    ui_colors.text_dim);
    struct rect result = rect_row(r, 1, 2, 0);
    int height = ui_metrics.text * 7 / 8;
    number_draw(rect_centered(result, result.w, height), text,
                ui_colors.text);
    ui_mirror_resume(mirrored);
}

static struct ui_list list = { .draw_row = draw_row, .first_id = ID_ROWS };

static void history_enter(void)
{
    list.selected = 0;
    list.area.h = 0;                    /* from the top */
}

static void history_draw(void)
{
    struct rect area = ui_screen_area();
    int count = state.history.count;

    ui_header_action(&area, ui_tr(CALC_HISTORY), false,
                     count ? UI_ICON_TRASH : UI_ICON_NONE, ID_CLEAR);
    if (count == 0) {
        ui_message(area, UI_ICON_CLOCK, ui_tr(CALC_NO_SUMS),
                   ui_tr(CALC_PRESS_EQUALS));
        return;
    }
    ui_key_hint(&area, ui_tr(CALC_USE_RESULT), NULL);
    list.count = count + CLEAR_ROWS;
    list.row_height = 2 * ui_metrics.text + 2 * ui_metrics.gap;
    ui_list(area, &list);
}

static bool clear_history(void)
{
    if (ui_confirm(ui_tr(CALC_CLEAR_HISTORY_ASK)))
        state.history.count = 0;
    return true;
}

static bool row_chosen(const struct ui_event *event)
{
    int index = event->target - ID_ROWS;
    const struct history_entry *entry;

    if (event->target == ID_CLEAR || index == state.history.count)
        return clear_history();
    if (index < 0 || index > state.history.count)
        return false;

    entry = history_get(&state.history, index);
    if (event->type == UI_ACTIVATE_LONG)
        calculator_edit(&state.calculator, entry->tokens);
    else
        calculator_insert_number(&state.calculator, entry->value);
    ui_pop();
    return true;
}

static bool history_event(const struct ui_event *event)
{
    if (event->type == UI_ACTIVATE || event->type == UI_ACTIVATE_LONG)
        return row_chosen(event);
    return ui_list_event(&list, event);
}

const struct ui_screen history_screen = {
    .name = "history", .enter = history_enter, .draw = history_draw,
    .event = history_event,
};
