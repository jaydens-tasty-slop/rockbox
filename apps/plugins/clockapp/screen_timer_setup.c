/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A new timer: how long, by wheels or by one of the usual times. */
#include "clock.h"
#include "calendar.h"
#include "state.h"
#include "timers.h"
#include "lib/wheel_row.h"

/* In the order Right goes through them */
enum { ID_HOURS = 1, ID_MINUTES, ID_SECONDS, ID_PRESETS };

/* A timer that runs out shows over any screen, and this one follows it */
enum { HOURS = WHEELS_ON_TOP, MINUTES, SECONDS_WHEEL };
#define WHEEL_COUNT 3

static const uint8_t preset_minutes[] = { 1, 3, 5, 10 };
#define PRESET_COUNT ((int)ARRAYLEN(preset_minutes))
#define PRESET_TEXT  24

static void set_up_wheels(void)
{
    wheel_set_up_digits(HOURS, ID_HOURS, 23);
    wheel_set_up_digits(MINUTES, ID_MINUTES, 59);
    wheel_set_up_digits(SECONDS_WHEEL, ID_SECONDS, 59);
}

static void set_duration(int32_t duration)
{
    int seconds = duration / CS_PER_SECOND;

    wheels[HOURS].value = seconds / 3600 % 24;
    wheels[MINUTES].value = seconds / 60 % 60;
    wheels[SECONDS_WHEEL].value = seconds % 60;
}

static int32_t duration(void)
{
    return wheels[HOURS].value * CS_PER_HOUR +
           wheels[MINUTES].value * CS_PER_MINUTE +
           wheels[SECONDS_WHEEL].value * CS_PER_SECOND;
}

static int chosen_preset(void)
{
    for (int i = 0; i < PRESET_COUNT; i++)
        if (duration() == preset_minutes[i] * CS_PER_MINUTE)
            return i;
    return -1;
}

/* ---- drawing ---- */

static void draw_end(struct rect r)
{
    char text[END_TEXT];

    if (!time_is_set() ||
        (ui_has_few_lines() && !ui_is_read() && r.h < ui_metrics.text))
        return;
    format_end_time(text, end_minute(duration()));
    ui_text(r, text, ui_colors.text_dim, UI_CENTER);
}

static void name_targets(void)
{
    static const char *const names[] = {
        "Hours", "Minutes", "Seconds", "1 min", "3 min", "5 min", "10 min",
    };

    for (int i = 0; i < (int)ARRAYLEN(names); i++)
        ui_name(ID_HOURS + i, names[i]);
}

/* On a small screen with a large font only the last has the unit */
static const char *preset_format(int preset)
{
    if (!ui_has_large_font() || ui_is_read())
        return ui_tr(CLOCK_PRESET);
    return UI_SMALL && preset < PRESET_COUNT - 1 ? "%d"
                                                 : ui_tr(CLOCK_PRESET_SHORT);
}

static void draw_presets(struct rect r)
{
    char texts[PRESET_COUNT][PRESET_TEXT];
    const char *names[PRESET_COUNT];

    for (int i = 0; i < PRESET_COUNT; i++) {
        rb->snprintf(texts[i], PRESET_TEXT, preset_format(i),
                     preset_minutes[i]);
        names[i] = texts[i];
    }
    ui_segments(r, names, PRESET_COUNT, chosen_preset(), ID_PRESETS);
}

static void draw(void)
{
    struct rect area = ui_screen_area();
    int presets_height = UI_TOUCH ? ui_metrics.target : ui_metrics.button;
    int wheels_height;

    ui_header(&area, ui_tr(CLOCK_TIMER), true);
    wheels_done_draw(&area, ui_tr(CLOCK_START), UI_POSITIVE);
    name_targets();
    wheels_height = area.h / 2;
    if (UI_TOUCH)                       /* the end has its line below them */
        wheels_height = MIN(wheels_height, area.h - ui_metrics.gap -
                                           presets_height - ui_metrics.text);
    wheel_row_draw(rect_cut_top(&area, wheels_height), &wheels[HOURS],
                   WHEEL_COUNT, ":");
    rect_cut_top(&area, ui_metrics.gap);
    draw_presets(rect_cut_top(&area, presets_height));
    draw_end(area);
}

/* ---- events ---- */

/* New on the screen, and not only uncovered: then the wheels stay */
static void enter(void)
{
    if (ui_focus() != 0)
        return;
    set_up_wheels();
    set_duration(state.last_duration);
    ui_set_focus(ID_HOURS);
}

static void start(void)
{
    int timer = duration() ? timer_add(duration()) : -1;

    if (timer >= 0)
        timers_show(timer);
    else if (duration())
        ui_toast(ui_tr(CLOCK_MOST_TIMERS));
}

static void use_preset(int id)
{
    if (id >= ID_PRESETS && id < ID_PRESETS + PRESET_COUNT)
        set_duration(preset_minutes[id - ID_PRESETS] * CS_PER_MINUTE);
}

static bool go_back(void)
{
    if (!timer_count())
        return false;
    timers_show_all();
    return true;
}

static bool event(const struct ui_event *event)
{
    if (wheel_row_event(&wheels[HOURS], WHEEL_COUNT, event) ||
        step_through_fields(event, ID_HOURS, ID_PRESETS + PRESET_COUNT - 1))
        return true;
    switch (event->type) {
    case UI_KEY_SELECT:                 /* on a preset: start that one */
        if (ui_is_focused(ui_focus()))
            use_preset(ui_focus());
        start();
        return true;
    case UI_ACTIVATE:
        if (event->target == ID_WHEELS_DONE)
            start();
        else
            use_preset(event->target);
        return true;
    case UI_KEY_MENU:
        clock_menu(CLOCK_TIMER, NULL, 0);
        return true;
    case UI_KEY_BACK:
        return go_back();
    default:
        return false;
    }
}

const struct ui_screen timer_setup_screen = {
    .name = "timer", .enter = enter, .draw = draw, .event = event,
};
