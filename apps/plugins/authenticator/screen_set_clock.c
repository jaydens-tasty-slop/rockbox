/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Sets the player's clock. It starts at second 0 when Set is pressed. */
#include "authenticator.h"
#include "moment.h"
#include "lib/time_wheels.h"

static void set_up_wheels(void)
{
    struct tm time = moment_best_guess();

    time_wheels_set_up(time.tm_hour, time.tm_min);
    date_wheels_set_up(&time, CLOCK_FIRST_YEAR);
}

static void use_chosen_time(void)
{
    struct tm time = time_and_date_on_wheels();

    if (rb->set_time(&time) == 0)
        ui_pop();
    else
        ui_toast(ui_tr(AUTHENTICATOR_CLOCK_FAILED));
}

static void draw(void)
{
    /* a large font: the wheels need the room */
    const char *note = ui_has_few_lines() ? ""
                       : ui_tr(ui_has_large_font()
                               ? AUTHENTICATOR_SET_NOTE_SHORT
                               : AUTHENTICATOR_SET_NOTE);
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(AUTHENTICATOR_SET_CLOCK_SHORT), true);
    wheels_done_draw(&area, ui_tr(AUTHENTICATOR_SET), UI_PRIMARY);
    ui_text_wrapped(rect_cut_bottom(&area,
                                    ui_text_wrapped_height(area.w, note)),
                    note, ui_colors.text_dim, UI_CENTER);
    time_wheels_draw(rect_row(area, 0, 2, ui_metrics.gap));
    date_wheels_draw(rect_row(area, 1, 2, ui_metrics.gap));
}

static bool event(const struct ui_event *event)
{
    /* before the wheels, which lead to what is below them */
    if (step_through_time(event, ID_WHEEL_YEAR) ||
        time_wheels_event(event) || date_wheels_event(event) ||
        plain_menu_event(ui_tr(AUTHENTICATOR_SET_CLOCK), event))
        return true;
    if (is_back_from_hour(event))
        ui_pop();
    else if (wheels_done_event(event, ID_WHEEL_YEAR))
        use_chosen_time();
    else
        return false;
    return true;
}

void set_clock_open(void)
{
    static const struct ui_screen set_clock_screen = {
        .name = "setclock", .draw = draw, .event = event,
    };

    set_up_wheels();
    ui_push(&set_clock_screen);
    ui_set_focus(ID_WHEEL_HOUR);
}
