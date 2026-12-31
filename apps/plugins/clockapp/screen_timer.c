/* SPDX-License-Identifier: GPL-2.0-or-later */
/* One timer, as a fuse that burns down; and how the timers' three screens
 * follow each other: they share one place on the stack. */
#include "clock.h"
#include "action_bar.h"
#include "big_time.h"
#include "calendar.h"
#include "fuse.h"
#include "sound.h"
#include "state.h"
#include "timers.h"

#define TICKS_PER_SECOND 5

static int timer;                       /* the one on the screen */

/* What is shown, read once for each frame */
static int32_t shown_left;
static int shown_end;                   /* the minute of the day; -1: none */

static struct { struct rect time, fuse; } places;

static void read_timer(void)
{
    shown_left = timer_left(timer);
}

/* The end doesn't move while the timer runs, so it isn't read in tick() */
static void read_end(void)
{
    bool has_end = timer_is_running(timer) && time_is_set();

    shown_end = has_end ? end_minute(shown_left) : -1;
}

/* When it ends, or how long it was */
static void format_note(char text[END_TEXT])
{
    char duration[TIME_TEXT];

    text[0] = '\0';
    if (shown_left <= 0) {
        format_duration(duration, state.timers[timer].duration, SECONDS);
        ui_format(text, END_TEXT, ui_tr(CLOCK_TIMER_OVER), duration);
    } else if (shown_end >= 0)
        format_end_time(text, shown_end);
}

/* ---- the two actions ---- */

static void pause_timer(void)
{
    timer_pause(timer);
}

static void resume_timer(void)
{
    timer_resume(timer);
}

static void add_a_minute(void)
{
    char time[TIME_TEXT];

    timer_extend(timer, CS_PER_MINUTE);
    if (!ui_speaks())
        return;
    format_time_left(time, timer_left(timer));
    ui_say(time);
}

static void restart_timer(void)
{
    timer_restart(timer);
}

static void cancel_timer(void)
{
    timer_cancel(timer);
    if (timer_count())
        timers_show_all();
    else
        timers_show_setup();
}

static const struct action_bar while_running = {
    .main = { CLOCK_PAUSE, UI_POSITIVE, pause_timer },
    .second = { CLOCK_ADD_MINUTE, UI_SECONDARY, add_a_minute },
};
static const struct action_bar while_paused = {
    .main = { CLOCK_RESUME, UI_POSITIVE, resume_timer },
    .second = { LANG_CANCEL_0, UI_NEGATIVE, cancel_timer },
};
static const struct action_bar when_over = {
    .main = { CLOCK_STOP, UI_NEGATIVE, cancel_timer },
    .second = { CLOCK_RESTART, UI_SECONDARY, restart_timer },
};

static const struct action_bar *actions(void)
{
    if (shown_left <= 0)
        return &when_over;
    return timer_is_running(timer) ? &while_running : &while_paused;
}

/* ---- drawing ---- */

static void draw(void)
{
    struct rect area = ui_screen_area();
    bool is_over = shown_left <= 0;
    ui_color color = is_over ? ui_colors.negative : ui_colors.text;
    char number[32], note[END_TEXT], time[TIME_TEXT];

    rb->snprintf(number, sizeof(number), ui_tr(CLOCK_TIMER_NUMBER), timer + 1);
    ui_header(&area, timer_count() > 1 ? number : ui_tr(CLOCK_TIMER), true);
    action_bar_draw(&area, actions());

    ui_text(rect_cut_top(&area, ui_metrics.text),
            timer_status(timer, shown_left),
            is_over ? ui_colors.negative : ui_colors.text_dim, UI_CENTER);
    rect_cut_top(&area, ui_metrics.gap);
    places.time = rect_cut_top(&area, area.h * 45 / 100);
    format_time_left(time, shown_left);
    big_time_draw(places.time, time, color, UI_CENTER);
    places.fuse = rect_cut_top(&area, FUSE_HEIGHT);
    fuse_draw(places.fuse, timer_permille(timer, shown_left));
    format_note(note);
    ui_say_times_of_day(!is_over);
    ui_text(rect_cut_top(&area, ui_metrics.text), note, ui_colors.text_dim,
            UI_CENTER);
    ui_say_times_of_day(false);
}

static void tick(void)
{
    int32_t left_before = shown_left;
    char before[TIME_TEXT], now[TIME_TEXT];

    read_timer();
    if (left_before > 0 && shown_left <= 0) {
        ui_redraw();
        return;
    }
    format_time_left(before, left_before);
    format_time_left(now, shown_left);
    big_time_redraw(places.time, before, now, UI_CENTER);
    fuse_redraw(places.fuse, timer_permille(timer, left_before),
                timer_permille(timer, shown_left));
}

static void enter(void)
{
    ui_set_tick_rate(timer_is_running(timer) ? TICKS_PER_SECOND : 0);
    read_timer();
    read_end();
}

static bool event(const struct ui_event *event)
{
    if (timers_silence(event))
        return true;
    if (action_bar_event(actions(), event)) {
        if (timer_is_used(timer))
            enter();
        return true;
    }
    if (event->type == UI_KEY_MENU) {
        timers_menu();
        return true;
    }
    if (event->type == UI_KEY_BACK && timer_count() > 1) {
        timers_show_list();
        return true;
    }
    return false;
}

static const struct ui_screen timer_screen = {
    .name = "timer-view", .enter = enter, .draw = draw, .event = event,
    .tick = tick,
};

/* ---- which screen shows ---- */

static void show(const struct ui_screen *screen)
{
    const struct ui_screen *current = ui_current();

    if (current == &timer_screen || current == &timer_setup_screen ||
        current == &timer_list_screen)
        ui_replace(screen);
    else
        ui_push(screen);
}

void timers_show(int index)
{
    timer = index;
    show(&timer_screen);
}

void timers_show_list(void)
{
    show(&timer_list_screen);
}

void timers_show_setup(void)
{
    show(&timer_setup_screen);
}

void timers_show_all(void)
{
    if (timer_count() == 0)
        timers_show_setup();
    else if (timer_count() == 1)
        timers_show(timer_soonest());
    else
        timers_show_list();
}

void timers_open(void)
{
    timers_show_all();
}

/* ---- what the timer and the list share ---- */

bool timers_silence(const struct ui_event *event)
{
    bool is_answer = event->type == UI_ACTIVATE ||
                     event->type == UI_TOUCH_TAP ||
                     (event->type >= UI_KEY_UP && event->type <= UI_KEY_BACK);

    if (!is_answer || !sound_is_on(SOUND_TIMER))
        return false;
    sound_stop(SOUND_TIMER);
    return true;
}

void timers_menu(void)
{
    static const ui_text_id entries[] = { CLOCK_NEW_TIMER, CLOCK_CANCEL_ALL };

    switch (clock_menu(CLOCK_TIMER, entries, ARRAYLEN(entries))) {
    case 0:
        if (timer_count() < MAX_TIMERS)
            timers_show_setup();
        else
            ui_toast(ui_tr(CLOCK_MOST_TIMERS));
        break;
    case 1:
        if (!ui_confirm(ui_tr(CLOCK_CANCEL_ALL_ASK)))
            break;
        timer_cancel_all();
        timers_show_setup();
        break;
    }
}
