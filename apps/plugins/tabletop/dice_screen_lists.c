/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The saved sets, and the last rolls. */
#include "dice.h"
#include "dice_state.h"
#include "dice_tray.h"

/* ---- saved sets ---- */

enum { ID_ROWS = 1 };

static void draw_saved_row(struct rect r, int index, bool focused);

static struct ui_list saved_list = {
    .draw_row = draw_saved_row, .first_id = ID_ROWS,
};

/* The first row saves what is on the tray, unless that is saved already */
static int rows_before_sets(void)
{
    return saved_find(&state.roll.set) < 0 ? 1 : 0;
}

static void draw_saved_row(struct rect r, int index, bool focused)
{
    char label[SET_LABEL], text[SET_LABEL + 16];
    int lowest, highest, set = index - rows_before_sets();

    (void)focused;
    if (set < 0) {
        set_label(label, &state.roll.set);
        rb->snprintf(text, sizeof(text), ui_tr(TABLETOP_SAVE_ROW), label);
        ui_list_row(r, UI_ICON_PLUS, text, NULL);
        return;
    }
    set_label(label, &state.saved[set]);
    set_range(&state.saved[set], &lowest, &highest);
    write_range(text, sizeof(text), lowest, highest);
    ui_list_row(r, UI_ICON_NONE, label, text);
}

static void draw_saved(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(TABLETOP_SAVED_DICE), true);
    ui_key_hint(&area, UI_SMALL ? ui_tr(TABLETOP_HOLD_REMOVE)
                : ui_hint_that_fits(ui_tr(TABLETOP_USE_HOLD_REMOVE),
                                    ui_tr(TABLETOP_HOLD_REMOVE)),
                NULL);
    saved_list.count = rows_before_sets() + state.saved_count;
    if (UI_TOUCH && saved_list.count)
        ui_text(rect_cut_bottom(&area, ui_metrics.text + ui_metrics.gap),
                ui_tr(TABLETOP_HOLD_A_ROW), ui_colors.text_dim, UI_CENTER);
    ui_list(area, &saved_list);
}

static void use_row(int set)
{
    if (set < 0) {
        if (!saved_add(&state.roll.set))
            ui_toast(ui_tr(TABLETOP_NO_ROOM_FOR_MORE));
        return;
    }
    if (!set_equals(&state.saved[set], &state.roll.set)) {
        state_use_set(&state.saved[set]);
        tray_stop();
    }
    ui_pop();
}

static bool saved_event(const struct ui_event *event)
{
    int set = event->target - ID_ROWS - rows_before_sets();

    if (ui_list_event(&saved_list, event))
        return true;
    switch (event->type) {
    case UI_ACTIVATE:
        use_row(set);
        return true;
    case UI_ACTIVATE_LONG:
        if (set >= 0 && ui_confirm(ui_tr(TABLETOP_REMOVE_THESE)))
            saved_remove(set);
        return true;
    case UI_KEY_MENU:
        dice_menu(ui_tr(TABLETOP_DICE), NULL, 0);
        return true;
    default:
        return false;
    }
}

void saved_open(void)
{
    static const struct ui_screen saved_screen = {
        .name = "saved", .draw = draw_saved, .event = saved_event,
    };

    ui_push(&saved_screen);
}

/* ---- the last rolls ---- */

static void draw_history_row(struct rect r, int index, bool focused)
{
    const struct roll *roll = history_get(index);
    char label[SET_LABEL], parts[80], sum[8];

    (void)focused;
    r = rect_inset(r, ui_metrics.gap / 2, 2);
    rb->snprintf(sum, sizeof(sum), "%d", roll_sum(roll));
    ui_digits(rect_inset(rect_cut_right(&r, r.w / 4), 0, r.h / 5), sum,
              index ? ui_colors.text : ui_colors.accent, UI_RIGHT);
    set_label(label, &roll->set);
    write_roll_parts(parts, sizeof(parts), roll);
    ui_text(rect_row(r, 0, 2, 0), parts, ui_colors.text, UI_LEFT);
    ui_text(rect_row(r, 1, 2, 0), label, ui_colors.text_dim, UI_LEFT);
}

static struct ui_list history_list = { .draw_row = draw_history_row };

static void draw_history(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(TABLETOP_HISTORY), true);
    history_list.count = state.history_count;
    history_list.row_height = 2 * ui_metrics.text + ui_metrics.gap;
    if (state.history_count)
        ui_list(area, &history_list);
    else
        ui_message(area, UI_ICON_CLOCK, ui_tr(TABLETOP_NO_ROLLS), NULL);
}

static void open_history_menu(void)
{
    const char *const entries[] = { ui_tr(TABLETOP_CLEAR_HISTORY) };

    if (dice_menu(ui_tr(TABLETOP_HISTORY), entries, ARRAYLEN(entries)) == 0)
        history_clear();
}

static bool history_event(const struct ui_event *event)
{
    if (ui_list_event(&history_list, event))
        return true;
    if (event->type != UI_KEY_MENU)
        return false;
    open_history_menu();
    return true;
}

void history_open(void)
{
    static const struct ui_screen history_screen = {
        .name = "history", .draw = draw_history, .event = history_event,
    };

    ui_list_show(&history_list, 0);
    ui_push(&history_screen);
}
