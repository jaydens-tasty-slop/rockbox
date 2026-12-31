/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The timers, when there are two or more. */
#include "clock.h"
#include "big_time.h"
#include "calendar.h"
#include "timers.h"

#define TICKS_PER_SECOND 5

enum { ID_NEW = 1, ID_ROWS };

static int8_t rows[MAX_TIMERS];         /* the timer in each row */
static int timer_rows;                  /* with keys "New timer" follows */

/* What is shown, read once for each frame */
static int32_t shown_left[MAX_TIMERS];
static struct rect time_areas[MAX_TIMERS];

static void read_timers(void)
{
    for (int i = 0; i < MAX_TIMERS; i++)
        shown_left[i] = timer_left(i);
}

/* ---- drawing ---- */

/* How much of the timer is left, under its time */
static struct rect bar_area(int index)
{
    struct rect bar = time_areas[index];
    int height = UI_SMALL ? 2 : 4;

    bar.y = rect_bottom(bar) + height;
    bar.h = height;
    return bar;
}

/* Beside hours there may be no room; the colour says it too */
static bool status_fits(struct rect r, const char *time, const char *status)
{
    return ui_digits_width(big_time_height(r, time), time) +
           ui_text_width(status) + ui_metrics.gap <= r.w;
}

static void draw_timer(struct rect r, int index)
{
    int timer = rows[index];
    int32_t left = shown_left[timer];
    bool is_over = left <= 0;
    ui_color color = is_over ? ui_colors.negative
                   : timer_is_running(timer) ? ui_colors.positive
                   : ui_colors.text;
    char time[TIME_TEXT];

    r = rect_inset(r, 0, UI_SMALL ? 2 : ui_metrics.gap);
    rect_cut_bottom(&r, UI_SMALL ? 4 : 8);
    time_areas[index] = r;
    ui_progress(bar_area(index), timer_permille(timer, left), ui_colors.text);
    format_time_left(time, left);
    if (!(UI_TIGHT || ui_has_large_font()) || ui_is_read() ||
        status_fits(r, time, timer_status(timer, left)))
        ui_text(r, timer_status(timer, left),
                is_over ? ui_colors.negative : ui_colors.text_dim, UI_RIGHT);
    big_time_draw(r, time, color, UI_LEFT);
}

static void draw_row(struct rect r, int index, bool focused)
{
    (void)focused;
    if (index < timer_rows)
        draw_timer(r, index);
    else
        ui_list_row(r, UI_ICON_PLUS, ui_tr(CLOCK_NEW_TIMER), NULL);
}

static struct ui_list list = { .first_id = ID_ROWS, .draw_row = draw_row };

static void draw(void)
{
    struct rect area = ui_screen_area();
    bool has_room = timer_rows < MAX_TIMERS;

    ui_header_action(&area, ui_tr(CLOCK_TIMERS), true,
                     has_room ? UI_ICON_PLUS : UI_ICON_NONE, ID_NEW);
    ui_key_hint(&area, ui_tr(UI_OPEN), NULL);
    list.count = timer_rows + (!UI_TOUCH && has_room ? 1 : 0);
    list.row_height = area.h / MAX_TIMERS;
    ui_list(area, &list);
}

/* ---- the timers run ---- */

static void enter(void)
{
    timer_rows = 0;
    for (int i = 0; i < MAX_TIMERS; i++)
        if (timer_is_used(i))
            rows[timer_rows++] = i;
    ui_set_tick_rate(timers_are_running() ? TICKS_PER_SECOND : 0);
    read_timers();
}

static void redraw_row(int index, int32_t before)
{
    int timer = rows[index];
    int32_t now = shown_left[timer];
    char text_before[TIME_TEXT], text_now[TIME_TEXT];
    struct rect bar = bar_area(index);

    format_time_left(text_before, before);
    format_time_left(text_now, now);
    big_time_redraw(time_areas[index], text_before, text_now, UI_LEFT);
    if (bar.w * timer_permille(timer, before) / 1000 !=
        bar.w * timer_permille(timer, now) / 1000)
        ui_redraw_rect(bar);
}

static void tick(void)
{
    int32_t before[MAX_TIMERS];

    memcpy(before, shown_left, sizeof(before));
    read_timers();
    for (int i = 0; i < timer_rows; i++)
        redraw_row(i, before[rows[i]]);
}

/* ---- events ---- */

static bool event(const struct ui_event *event)
{
    if (timers_silence(event) || ui_list_event(&list, event))
        return true;
    if (event->type == UI_KEY_MENU) {
        timers_menu();
        return true;
    }
    if (event->type != UI_ACTIVATE)
        return false;

    int row = event->target - ID_ROWS;
    if (row >= 0 && row < timer_rows)
        timers_show(rows[row]);
    else
        timers_show_setup();
    return true;
}

const struct ui_screen timer_list_screen = {
    .name = "timer-list", .enter = enter, .draw = draw, .event = event,
    .tick = tick,
};
