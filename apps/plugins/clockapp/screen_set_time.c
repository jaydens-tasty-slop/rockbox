/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Set the time and the date. By touch the date has a screen of its own. */
#include "clock.h"
#include "calendar.h"
#include "state.h"
#include "value_row.h"
#include "lib/set_clock.h"
#include "lib/time_wheels.h"

/* After the wheels, in the order Right goes through them */
enum { ID_DATE = ID_WHEEL_YEAR + 1 };

/* ---- the wheels' values ---- */

/* The nearest to the present that is known */
static struct tm best_guess(void)
{
    time_t last_seen = state.last_seen;
    struct tm guess;

    if (time_is_set())
        return *time_now();
    rb->gmtime_r(&last_seen, &guess);
    return clock_is_set(&guess) ? guess : build_time();
}

static void set_up_wheels(void)
{
    struct tm time = best_guess();

    time_wheels_set_up(time.tm_hour, time.tm_min);
    date_wheels_set_up(&time, CLOCK_FIRST_YEAR);
}

static void use_chosen_time(void)
{
    struct tm time = time_and_date_on_wheels();

    if (rb->set_time(&time) != 0) {
        ui_toast(ui_tr(CLOCK_SET_FAILED));
        return;
    }
    ui_log("time set %04d-%02d-%02d %02d:%02d", time.tm_year + 1900,
           time.tm_mon + 1, time.tm_mday, time.tm_hour, time.tm_min);
    state.last_seen = seconds_now();
    ui_pop();
}

/* ---- the date by touch ---- */

static void name_wheels(void)
{
    ui_name(ID_WHEEL_HOUR, "Hour");
    ui_name(ID_WHEEL_MINUTE, "Minute");
    ui_name(ID_WHEEL_DAY, "Day");
    ui_name(ID_WHEEL_MONTH, "Month");
    ui_name(ID_WHEEL_YEAR, "Year");
}

static void draw_date_screen(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(CLOCK_SET_DATE), false);
    wheels_done_draw(&area, ui_tr(UI_DONE), UI_PRIMARY);
    name_wheels();
    date_wheels_draw(rect_cut_top(&area, area.h * 3 / 4));
}

static bool date_event(const struct ui_event *event)
{
    if (date_wheels_event(event))
        return true;
    if (!wheels_done_event(event, ID_WHEEL_YEAR))
        return false;
    ui_pop();
    return true;
}

static void set_date_open(void)
{
    static const struct ui_screen set_date_screen = {
        .name = "setdate", .draw = draw_date_screen, .event = date_event,
    };

    ui_push(&set_date_screen);
    ui_set_focus(ID_WHEEL_DAY);
}

/* ---- the time ---- */

/* Only where it has happened, and there is room to say it */
static void draw_note(struct rect r)
{
    const char *note = ui_tr(CLOCK_FORGETS_TIME);

    if (state.time_lost_once && ui_text_wrapped_height(r.w, note) <= r.h)
        ui_text_wrapped(r, note, ui_colors.text_dim, UI_CENTER);
}

/* With the weekday, which mktime() doesn't work out */
static struct tm chosen_day(void)
{
    struct tm day = time_and_date_on_wheels();
    time_t seconds = rb->mktime(&day);

    rb->gmtime_r(&seconds, &day);
    return day;
}

static void draw_date_row(struct rect r)
{
    struct tm time = chosen_day();
    char date[UI_DATE_TEXT];

    /* with a large font the year is on the date's own screen */
    if (ui_has_large_font() && !ui_is_read())
        ui_format_day(date, &time);
    else
        ui_format_day_year(date, &time);
    value_row(r, ui_tr(LANG_DATE), date, ID_DATE);
}

static void draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(CLOCK_SET_TIME), true);
    wheels_done_draw(&area, ui_tr(CLOCK_KEY_SET), UI_PRIMARY);
    name_wheels();
    if (UI_TOUCH) {
        time_wheels_draw(rect_cut_top(&area, area.h * 11 / 20));
        draw_date_row(rect_cut_top(&area, ui_metrics.row));
    } else {
        int note = state.time_lost_once && !ui_has_few_lines()
                   ? 2 * ui_metrics.text + 2 : 0;
        struct rect rows = area;
        area = rect_cut_bottom(&rows, note);
        time_wheels_draw(rect_row(rows, 0, 2, ui_metrics.gap));
        date_wheels_draw(rect_row(rows, 1, 2, ui_metrics.gap));
    }
    draw_note(area);
}

static bool wheels_event(const struct ui_event *event)
{
    /* Right on the last wheel leads down to the date */
    if (UI_TOUCH)
        return time_wheels_event(event) ||
               step_through_time(event, ID_WHEEL_HALF);
    return step_through_time(event, ID_WHEEL_YEAR) ||
           time_wheels_event(event) || date_wheels_event(event);
}

static bool event(const struct ui_event *event)
{
    if (wheels_event(event))
        return true;
    if (is_back_from_hour(event))
        ui_pop();
    else if (wheels_done_event(event, ID_WHEEL_YEAR))
        use_chosen_time();
    else if (event->type == UI_ACTIVATE && event->target == ID_DATE)
        set_date_open();
    else if (event->type == UI_KEY_MENU)
        clock_menu(CLOCK_SET_TIME, NULL, 0);
    else
        return false;
    return true;
}

void set_time_open(void)
{
    static const struct ui_screen set_time_screen = {
        .name = "settime", .draw = draw, .event = event,
    };

    set_up_wheels();
    ui_push(&set_time_screen);
    ui_set_focus(ID_WHEEL_HOUR);
}
