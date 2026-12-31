/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The first screen: the time, and what each of the tools is doing. The tools
 * are tiles by touch and rows with keys. */
#include "clock.h"
#include "alarms.h"
#include "bead.h"
#include "big_time.h"
#include "calendar.h"
#include "game.h"
#include "state.h"
#include "stopwatch.h"
#include "timers.h"
#include "tool_icons.h"
#include "value_row.h"

/* Looks a second at what is running */
#define IDLE_TICK_HZ      5
#define STOPWATCH_TICK_HZ 10            /* it shows tenths */

enum { ID_TIME = 1, ID_TOOLS };

static const struct {
    ui_text_id name, short_name;
    void (*open)(void);
} tools[TOOL_COUNT] = {
    [TOOL_ALARMS] = { CLOCK_ALARMS, CLOCK_ALARMS, alarms_open },
    [TOOL_STOPWATCH] = { CLOCK_STOPWATCH, CLOCK_STOPWATCH, stopwatch_open },
    [TOOL_TIMER] = { CLOCK_TIMER, CLOCK_TIMER, timers_open },
    [TOOL_GAME] = { CLOCK_GAME_CLOCK, CLOCK_GAME_CLOCK_SHORT, game_open },
};

/* ---- what the screen shows, read once for each frame ---- */

struct tool_status {
    char value[TIME_TEXT];      /* "": the word is shown */
    ui_text_id word;
    ui_color color;
    int fuse;                   /* permille of a timer left; -1: no timer */
    int more;                   /* timers besides the one shown */
};

static struct status {
    struct tm time;
    bool time_is_set, alarm_is_armed;
    struct tool_status tools[TOOL_COUNT];
} shown;

static void read_alarms(struct tool_status *status)
{
    int alarm = alarm_next(NULL), hour, minute;

    if (!time_is_set())
        rb->strcpy(status->value, "--:--");
    else if (alarm_any_missed()) {
        status->word = CLOCK_MISSED;
        status->color = ui_colors.negative;
    } else if (alarm >= 0) {
        alarm_ring_time(alarm, &hour, &minute);
        ui_format_clock_split(status->value, TIME_TEXT, hour, minute);
        status->color = ui_colors.accent;
    }
}

static void read_stopwatch(struct tool_status *status)
{
    format_duration(status->value, stopwatch_value(), TENTHS);
    if (stopwatch_is_running())
        status->color = ui_colors.positive;
    else if (stopwatch_value())
        status->color = ui_colors.text;
}

static void read_timers(struct tool_status *status)
{
    int timer = timer_soonest();
    int32_t left;

    if (timer < 0) {
        format_duration(status->value, state.last_duration, SECONDS);
        return;
    }
    left = timer_left(timer);
    format_time_left(status->value, left);
    status->fuse = timer_permille(timer, left);
    status->more = timer_count() - 1;
    status->color = left <= 0 ? ui_colors.negative
                  : timer_is_running(timer) ? ui_colors.positive
                  : ui_colors.text;
}

static void read_game(struct tool_status *status)
{
    format_time_left(status->value, game_time_left(state.game.current));
    if (game_result() != GAME_GOES_ON)
        status->color = ui_colors.negative;
    else if (state.game.started)
        status->color = state.game.paused ? ui_colors.text
                                          : ui_colors.positive;
}

static void read_all(void)
{
    static void (*const read[TOOL_COUNT])(struct tool_status *status) = {
        [TOOL_ALARMS] = read_alarms, [TOOL_STOPWATCH] = read_stopwatch,
        [TOOL_TIMER] = read_timers, [TOOL_GAME] = read_game,
    };

    memset(&shown, 0, sizeof(shown));
    shown.time = *time_now();
    shown.time_is_set = time_is_set();
    shown.alarm_is_armed = alarm_is_armed();
    for (int i = 0; i < TOOL_COUNT; i++) {
        shown.tools[i].word = CLOCK_ALARMS_OFF;
        shown.tools[i].fuse = -1;
        shown.tools[i].color = ui_colors.text_dim;
        read[i](&shown.tools[i]);
    }
}

static const char *tool_value(const struct tool_status *status,
                              char time[TIME_TEXT])
{
    if (!status->value[0])
        return ui_tr(status->word);
    rb->strcpy(time, status->value);
    ui_number_signs(time);
    return time;
}

/* What the colour of a tool's time means, for speech */
static const char *tool_state(int tool)
{
    int timer = timer_soonest();

    switch (tool) {
    case TOOL_STOPWATCH:
        return stopwatch_is_running() ? ui_tr(CLOCK_RUNNING)
               : stopwatch_value() ? ui_tr(CLOCK_PAUSED) : NULL;
    case TOOL_TIMER:
        return timer < 0 ? NULL : timer_status(timer, timer_left(timer));
    case TOOL_GAME:
        return !state.game.started || game_result() != GAME_GOES_ON ? NULL
               : ui_tr(state.game.paused ? CLOCK_PAUSED : CLOCK_RUNNING);
    default:
        return NULL;
    }
}

/* ---- layout ---- */

struct layout { struct rect time, track, tools; };

static struct layout lay_out(void)
{
    struct layout layout;
    struct rect area = ui_screen_area();

    rect_cut_top(&area, ui_metrics.header);
    layout.time = rect_cut_top(&area, area.h * 3 / 10);
    layout.track = rect_cut_top(&area, TRACK_SIZE);
    layout.tools = area;
    if (!UI_TOUCH)              /* clear of the edge of what has the focus */
        layout.time = rect_inset(layout.time, ui_metrics.gap, 2);
    return layout;
}

static struct rect tool_area(int tool)
{
    struct rect area = lay_out().tools;

    if (UI_TOUCH)
        return rect_cell(area, tool % 2, 2, tool / 2, 2, ui_metrics.gap);
    return rect_row(area, tool, TOOL_COUNT, 0);
}

/* For speech: where a word is said after all that is drawn */
static struct rect tool_state_area(int tool)
{
    struct rect area = tool_area(tool);

    area = rect_cut_right(&area, 2);
    return UI_TOUCH ? rect_cut_bottom(&area, 2) : area;
}

/* ---- drawing ---- */

static bool fits(const char *text, int width)
{
    return !ui_has_large_font() || ui_is_read() ||
           ui_text_least_width(text) <= width;
}

static const char *tool_name(int tool, int width)
{
    const char *name = ui_tr(tools[tool].name);

    return fits(name, width) ? name : ui_tr(tools[tool].short_name);
}

/* AM or PM, and with keys the bell that says an alarm is on: tiles say it
 * themselves */
static void draw_status(const char *half)
{
    struct rect area = ui_screen_area();
    struct rect bar = ui_bar_inside_corners(rect_cut_top(&area,
                                                         ui_metrics.header));

    if (UI_TOUCH)
        rect_cut_right(&bar, ui_metrics.target);
    else if (shown.alarm_is_armed)
        ui_icon(rect_cut_right(&bar, ui_metrics.icon), UI_ICON_BELL,
                ui_colors.accent);
    rect_cut_right(&bar, ui_metrics.gap);
    ui_text(bar, half, ui_colors.text_dim, UI_RIGHT);
}

static struct rect time_target(const struct layout *layout)
{
    return rect_inset(rect_union(layout->time, layout->track), 0, -2);
}

static void draw_time(const struct layout *layout)
{
    char digits[TIME_TEXT];
    const char *half = ui_format_clock_split(digits, TIME_TEXT,
                                             shown.time.tm_hour,
                                             shown.time.tm_min);
    struct rect target = time_target(layout);

    draw_status(half);
    ui_target(target, ID_TIME);
    row_background(target, ID_TIME);
    ui_say_times_of_day(true);
    big_time_draw(layout->time, digits, ui_colors.text, UI_CENTER);
    ui_say_times_of_day(false);
    ui_spoken(layout->track, half);     /* drawn above, out of the target */
    bead_track(layout->track, second_permille(&shown.time));
}

static void draw_unset_time(const struct layout *layout)
{
    struct rect card = time_target(layout);
    struct rect digits;

    rect_cut_bottom(&card, ui_metrics.gap);
    ui_card(card, ID_TIME);
    if (!ui_is_focused(ID_TIME))
        ui_outline_round(card, ui_metrics.radius, UI_SMALL ? 1 : 2,
                         ui_colors.negative);
    card = rect_inset(card, ui_metrics.gap, ui_metrics.gap);
    ui_text(rect_cut_bottom(&card, ui_metrics.text), ui_tr(CLOCK_SET_TIME),
            ui_colors.negative, UI_CENTER);
    digits = rect_centered(card, card.w, card.h * 3 / 4);
    big_time_draw(digits, "--:--", ui_colors.text_dim, UI_CENTER);
}

/* What the tile's value leaves out: how much of the timer is left, and that
 * there are more */
static void draw_timer_extras(struct rect tile,
                              const struct tool_status *status)
{
    char more[8];

    tile = rect_inset(tile, ui_metrics.radius, 2);
    if (status->fuse >= 0)
        ui_progress(rect_cut_bottom(&tile, 3), status->fuse, ui_colors.text);
    rect_cut_top(&tile, ui_metrics.gap * 3 / 4 - 2);
    if (status->more) {
        rb->snprintf(more, sizeof(more), "+%d", status->more);
        ui_text(rect_cut_top(&tile, ui_metrics.text), more,
                ui_colors.text_dim, UI_RIGHT);
    }
}

static void draw_tile(int tool)
{
    const struct tool_status *status = &shown.tools[tool];
    struct rect tile = tool_area(tool);
    char time[TIME_TEXT];

    ui_tile(tile, tool_name(tool, tile.w - 2 * ui_metrics.gap),
            tool_value(status, time), status->color, ID_TOOLS + tool);
    draw_timer_extras(tile, status);
}

static void draw_row(int tool)
{
    const struct tool_status *status = &shown.tools[tool];
    struct rect row = tool_area(tool);
    char value[TIME_TEXT + 16], time[TIME_TEXT];
    int width;

    ui_target(row, ID_TOOLS + tool);
    row_background(row, ID_TOOLS + tool);
    row = rect_inset(row, ui_metrics.gap, 0);
    tool_icon(rect_cut_left(&row, ui_metrics.icon), tool, ui_colors.text_dim);
    rect_cut_left(&row, ui_metrics.gap);
    rb->strlcpy(value, tool_value(status, time), sizeof(value));
    if (status->more)
        rb->snprintf(value, sizeof(value), "%s +%d", time, status->more);
    width = ui_text_width(value);
    if (ui_has_large_font())
        width += ui_metrics.gap;
    const char *name = tool_name(tool, row.w - width);
    if (!fits(name, row.w - width)) {
        /* one of the two: the icon is there in any case */
        if (status->color == ui_colors.text_dim)
            value[0] = '\0', width = 0;
        else
            name = "";
    }
    ui_text(rect_cut_right(&row, width), value, status->color, UI_RIGHT);
    ui_text(row, name, ui_colors.text, UI_LEFT);
}

static void draw(void)
{
    struct layout layout = lay_out();
    struct rect area = ui_screen_area();
    char day[UI_DATE_TEXT];

    ui_format_day(day, &shown.time);
    ui_header(&area, shown.time_is_set ? day : ui_tr(CLOCK_NAME), true);
    if (shown.time_is_set)
        draw_time(&layout);
    else
        draw_unset_time(&layout);
    for (int i = 0; i < TOOL_COUNT; i++) {
        ui_say_times_of_day(i == TOOL_ALARMS);
        if (UI_TOUCH)
            draw_tile(i);
        else
            draw_row(i);
        ui_spoken(tool_state_area(i), tool_state(i));
    }
}

/* ---- the clock goes on ---- */

static void redraw_time(const struct tm *before, const struct tm *now)
{
    struct layout layout = lay_out();
    char text_before[TIME_TEXT], text_now[TIME_TEXT];

    ui_format_clock_split(text_before, TIME_TEXT, before->tm_hour,
                          before->tm_min);
    ui_format_clock_split(text_now, TIME_TEXT, now->tm_hour,
                          now->tm_min);
    big_time_redraw(layout.time, text_before, text_now, UI_CENTER);
    bead_track_redraw(layout.track, second_permille(before),
                      second_permille(now));
}

static bool is_same_hour(const struct tm *a, const struct tm *b)
{
    return a->tm_hour == b->tm_hour && a->tm_mday == b->tm_mday &&
           a->tm_mon == b->tm_mon && a->tm_year == b->tm_year;
}

static void tick(void)
{
    struct status before = shown;

    read_all();

    /* the hour brings a new day, and AM and PM; and the clock may have been
     * set, which rb->get_time() tells up to a second later */
    if (shown.time_is_set != before.time_is_set ||
        shown.alarm_is_armed != before.alarm_is_armed ||
        !is_same_hour(&shown.time, &before.time)) {
        ui_redraw();
        return;
    }
    if (shown.time_is_set)
        redraw_time(&before.time, &shown.time);
    for (int i = 0; i < TOOL_COUNT; i++)
        if (rb->memcmp(&before.tools[i], &shown.tools[i],
                       sizeof(shown.tools[i])))
            ui_redraw_rect(tool_area(i));
}

static void enter(void)
{
    ui_set_tick_rate(stopwatch_is_running() ? STOPWATCH_TICK_HZ
                                            : IDLE_TICK_HZ);
    if (ui_focus() == 0)
        ui_set_focus(ID_TIME);
    read_all();
}

/* ---- events ---- */

static void open_menu(void)
{
    static const ui_text_id entries[] = {
        CLOCK_SET_TIME, CLOCK_FACE_SETTINGS
    };

    switch (clock_menu(CLOCK_NAME, entries, ARRAYLEN(entries))) {
    case 0:
        set_time_open();
        break;
    case 1:
        face_settings_open();
        break;
    }
}

static void activate(int target)
{
    if (target >= ID_TOOLS)
        tools[target - ID_TOOLS].open();
    else if (time_is_set())
        face_open();
    else
        set_time_open();
}

static bool event(const struct ui_event *event)
{
    if (ui_is_onward_press(event)) {
        activate(ui_focus());           /* a row's other way in */
        return true;
    }
    switch (event->type) {
    case UI_ACTIVATE:
        activate(event->target);
        return true;
    case UI_KEY_MENU:
        open_menu();
        return true;
    case UI_KEY_BACK:
        if (alarm_is_armed())
            clock_warn_of_alarms();
        return false;
    default:
        return false;
    }
}

const struct ui_screen dashboard_screen = {
    .name = "dash", .enter = enter, .draw = draw, .event = event,
    .tick = tick, .tick_hz = IDLE_TICK_HZ,
};
