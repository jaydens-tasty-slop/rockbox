/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A number from A to B: each on a wheel, and what was picked over them. */
#include "dice.h"
#include "dice_random.h"
#include "dice_state.h"

/* While it runs other numbers rush by */
#define RUSH_TICKS  (HZ * 6 / 10)
#define RUSH_CHANGE (HZ / 15)

enum { ID_LOW = 1, ID_HIGH, ID_PICK };

static struct ui_wheel low = { .max = LARGEST_NUMBER, .step = 1,
                               .id = ID_LOW };
static struct ui_wheel high = { .max = LARGEST_NUMBER, .step = 1,
                                .id = ID_HIGH };
static struct ui_anim rush;

/* Only to look at: the number picked is another */
static int rushing_number(void)
{
    unsigned step = ui_now() / RUSH_CHANGE;
    int count = state.number_high - state.number_low + 1;

    return state.number_low + step * 7919 % 10007 % count;
}

static void draw_number(struct rect r)
{
    bool rushes = ui_anim_running(&rush);
    char digits[8];
    int height;

    if (!rushes)
        ui_say_changes(r);
    if (state.number_picked < 0) {
        ui_text(r, ui_tr(TABLETOP_NONE_PICKED), ui_colors.text_dim, UI_CENTER);
        return;
    }
    rb->snprintf(digits, sizeof(digits), "%d",
                 rushes ? rushing_number() : state.number_picked);
    height = ui_digits_fit(r.w, r.h * 8 / 10, digits);
    ui_digits(rect_centered(r, r.w, height), digits,
              rushes ? ui_colors.text_dim : ui_colors.text, UI_CENTER);
    if (rushes)
        ui_animate(r);
}

static void draw_wheel(struct rect r, const char *name,
                       struct ui_wheel *wheel)
{
    ui_text(rect_cut_top(&r, ui_metrics.text), name, ui_colors.text_dim,
            UI_CENTER);
    ui_name(wheel->id, name);
    ui_wheel(r, wheel);
}

static void draw(void)
{
    struct rect area = ui_screen_area(), wheels;

    ui_header(&area, ui_tr(TABLETOP_PICK_A_NUMBER), true);
    ui_button(ui_cut_button_row(&area), ui_tr(TABLETOP_PICK), UI_PRIMARY,
              ID_PICK);
    wheels = rect_cut_bottom(&area, area.h * 55 / 100);
    draw_wheel(rect_column(wheels, 0, 2, ui_metrics.gap),
               ui_tr(TABLETOP_FROM), &low);
    draw_wheel(rect_column(wheels, 1, 2, ui_metrics.gap),
               ui_tr(TABLETOP_TO), &high);
    draw_number(area);
}

static void pick(void)
{
    random_stir(*rb->current_tick);
    state.number_picked = random_between(state.number_low,
                                         state.number_high);
    ui_anim_start(&rush, 0, 0, RUSH_TICKS, UI_EASE_LINEAR);
    ui_log("number %d", state.number_picked);
}

/* The one that is turned pushes the other before it */
static bool turn_wheels(const struct ui_event *event)
{
    int low_before = low.value, high_before = high.value;

    if (!ui_wheel_event(&low, event) && !ui_wheel_event(&high, event))
        return false;
    if (low.value != low_before)
        high.value = MAX(high.value, low.value);
    if (high.value != high_before)
        low.value = MIN(low.value, high.value);
    state.number_low = low.value;
    state.number_high = high.value;
    return true;
}

static bool event(const struct ui_event *event)
{
    if (turn_wheels(event))
        return true;
    if (event->type == UI_KEY_MENU)
        dice_menu(ui_tr(TABLETOP_PICK_A_NUMBER), NULL, 0);
    else if (event->type == UI_ACTIVATE)
        pick();
    else
        return false;
    return true;
}

void number_open(void)
{
    static const struct ui_screen number_screen = {
        .name = "number", .draw = draw, .event = event,
    };

    low.value = state.number_low;
    high.value = state.number_high;
    ui_push(&number_screen);
    ui_set_focus(ID_PICK);
}
