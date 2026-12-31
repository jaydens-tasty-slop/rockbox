/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The tray: the dice, their sum, and the button that rolls them. */
#include "dice.h"
#include "dice_random.h"
#include "dice_state.h"
#include "dice_tray.h"

enum { ID_ROLL = 1, ID_SAVED, ID_EDIT, ID_SUM, ID_DICE = 100 };

/* The sum grows to its size when the dice lie still; in percent */
static struct ui_anim sum_size;

/* ---- layout ---- */

struct layout { struct rect sum, detail, tray, buttons; };

/* One die alone says it itself */
static bool shows_sum(void)
{
    return set_dice(&state.roll.set) > 1 || state.roll.set.modifier;
}

static struct layout lay_out(struct rect area)
{
    struct layout layout;

    layout.buttons = ui_cut_button_row(&area);
    layout.sum = layout.detail = (struct rect){ area.x, area.y, area.w, 0 };
    if (shows_sum()) {
        layout.sum = rect_cut_top(&area, area.h * 26 / 100);
        layout.detail = rect_cut_top(&area, ui_metrics.text);
        rect_cut_top(&area, ui_metrics.gap);
    }
    layout.tray = area;
    return layout;
}

/* ---- the sum ---- */

static void draw_sum_digits(struct rect r)
{
    char digits[8];
    int height;

    rb->snprintf(digits, sizeof(digits), "%d", roll_sum(&state.roll));
    height = ui_digits_fit(r.w, r.h * 10 / 11, digits) *
             ui_anim_value(&sum_size) / 100;
    ui_digits(rect_centered(r, r.w, height), digits, ui_colors.text,
              UI_CENTER);
}

/* Until the sum is known: what it can be, or how to hold a die for those who
 * have never done it */
static void write_waiting(char *text, size_t size)
{
    int lowest, highest;

    if (tray_is_rolling() && !state.knows_holding) {
        rb->strlcpy(text, ui_tr(TABLETOP_HOW_TO_HOLD), size);
        return;
    }
    set_range(&state.roll.set, &lowest, &highest);
    write_range(text, size, lowest, highest);
}

static void draw_sum(const struct layout *layout)
{
    bool waits = !roll_is_done(&state.roll) || tray_is_rolling();
    struct rect whole = rect_union(layout->sum, layout->detail);
    char text[80];

    if (!shows_sum())
        return;
    if (tray_is_rolling() || ui_anim_running(&sum_size))
        ui_animate(whole);
    if (waits) {
        write_waiting(text, sizeof(text));
        ui_text(whole, text, ui_colors.text_dim, UI_CENTER);
        return;
    }
    ui_say_changes(whole);
    ui_target(whole, ID_SUM);
    if (ui_focus() == ID_SUM)           /* the sum has been said already */
        ui_spoken(whole, "History");
    if (ui_is_focused(ID_SUM) || ui_is_pressed(ID_SUM))
        ui_fill_round(whole, ui_metrics.radius, ui_colors.surface_high);
    draw_sum_digits(layout->sum);
    write_roll_parts(text, sizeof(text), &state.roll);
    ui_text(layout->detail, text, ui_colors.text_dim, UI_CENTER);
}

/* ---- the screen ---- */

static void draw_buttons(struct rect r)
{
    int width = MAX(r.h, ui_metrics.target);
    const char *text = ui_tr(TABLETOP_ROLL);

    ui_icon_button(rect_cut_left(&r, width), UI_ICON_BOOKMARK, UI_SECONDARY,
                   ID_SAVED);
    rect_cut_left(&r, ui_metrics.gap);
    ui_icon_button(rect_cut_left(&r, width), UI_ICON_EDIT, UI_SECONDARY,
                   ID_EDIT);
    rect_cut_left(&r, ui_metrics.gap);
    if (state.held && ui_text_width(ui_tr(TABLETOP_ROLL_REST)) <
                      r.w - 2 * ui_metrics.gap)
        text = ui_tr(TABLETOP_ROLL_REST);
    ui_button(r, text, UI_PRIMARY, ID_ROLL);
}

static void draw(void)
{
    struct rect area = ui_screen_area();
    struct layout layout;
    char label[SET_LABEL];

    set_label(label, &state.roll.set);
    ui_header(&area, label, true);
    layout = lay_out(area);
    ui_fill_round(layout.tray, ui_metrics.radius, ui_colors.surface);
    if (!shows_sum() && !tray_is_rolling())
        ui_say_changes(layout.tray);
    tray_draw(layout.tray, &state.roll, state.held, ID_DICE);
    draw_sum(&layout);
    draw_buttons(layout.buttons);
}

static void enter(void)
{
    ui_set_tick_rate(dice_shake_rate());
    if (!tray_is_rolling())
        ui_anim_start(&sum_size, 100, 100, 0, UI_EASE_LINEAR);
    ui_set_focus(ID_ROLL);
}

/* ---- events ---- */

static bool all_are_held(void)
{
    return state.held == (1u << set_dice(&state.roll.set)) - 1;
}

static void roll(void)
{
    if (all_are_held()) {
        ui_toast(ui_tr(TABLETOP_ALL_HELD));
        return;
    }
    state_roll();
    tray_throw(set_dice(&state.roll.set), state.held);
    ui_anim_start(&sum_size, 55, 100, HZ / 3, UI_EASE_BOUNCE);
    sum_size.start_tick = tray_rests_at();
    ui_log("roll %d", roll_sum(&state.roll));
}

void roll_from_above(void)
{
    ui_pop();
    roll();
}

static void hold_or_let_go(int die)
{
    if (!roll_is_done(&state.roll)) {
        ui_toast(ui_tr(TABLETOP_ROLL_FIRST));
        return;
    }
    state.held ^= 1u << die;
    state.knows_holding = 1;
}

static void open_menu(void)
{
    const char *const entries[] = {
        ui_tr(TABLETOP_TOSS_A_COIN), ui_tr(TABLETOP_PICK_A_NUMBER),
        ui_tr(TABLETOP_HISTORY),
        ui_tr(state.no_shaking ? TABLETOP_SHAKE_ON : TABLETOP_SHAKE_OFF),
    };
    static void (*const actions[])(void) = {
        coin_open, number_open, history_open,
    };
    int count = ARRAYLEN(entries);

#ifndef HAVE_ACCELEROMETER
    count--;
#endif
    int chosen = dice_menu(ui_tr(TABLETOP_DICE), entries, count);

    if (chosen == (int)ARRAYLEN(actions)) {
        state.no_shaking = !state.no_shaking;
        ui_set_tick_rate(dice_shake_rate());
    } else if (chosen >= 0)
        actions[chosen]();
}

static void activate(int target)
{
    switch (target) {
    case ID_ROLL:
        roll();
        break;
    case ID_SAVED:
        saved_open();
        break;
    case ID_EDIT:
        set_edit_open();
        break;
    case ID_SUM:
        history_open();
        break;
    default:
        hold_or_let_go(target - ID_DICE);
        break;
    }
}

static bool event(const struct ui_event *event)
{
    switch (event->type) {
    case UI_ACTIVATE:
        activate(event->target);
        return true;
    case UI_KEY_SELECT:                 /* a touch player's Play key */
        if (ui_is_focused(ui_focus()))
            return false;
        roll();
        return true;
    case UI_KEY_MENU:
        open_menu();
        return true;
    default:
        return false;
    }
}

static void tick(void)
{
    ui_set_tick_rate(dice_shake_rate());
    if (dice_was_shaken()) {
        roll();
        ui_redraw();
        ui_say_results();
    }
}

const struct ui_screen dice_roll_screen = {
    .name = "roll", .enter = enter, .draw = draw, .event = event,
    .tick = tick,
};
