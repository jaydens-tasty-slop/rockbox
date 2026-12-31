/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Clock: the time, alarms, a stopwatch, timers and a game clock. This file
 * is what goes on whatever is on the screen. */
#include "clock.h"
#include "alarms.h"
#include "calendar.h"
#include "game.h"
#include "sound.h"
#include "state.h"
#include "timers.h"
#include "lib/helper.h"
#include "plugintexts/clockapp_english.h"

#define IDLE_POLL_HZ 4
#define MOST_MENU_ENTRIES 5

static bool leave_for_music;

void clock_leave_for_music(void)
{
    leave_for_music = true;
    ui_quit();
}

void clock_warn_of_alarms(void)
{
    ui_splash(2 * HZ, ui_tr(CLOCK_ALARMS_NEED_APP));
}

void clock_set_backlight(void)
{
    switch (state.face.backlight) {
    case BACKLIGHT_OFF:
        rb->backlight_set_timeout(-1);
        break;
    case BACKLIGHT_ON:
        backlight_force_on();
        break;
    default:
        backlight_use_settings();
        break;
    }
}

int clock_menu(int title, const ui_text_id *entries, int count)
{
    const char *texts[MOST_MENU_ENTRIES];
    const struct ui_app_menu menu = {
        .title = ui_tr(title), .entries = texts, .count = count,
        .help = ui_tr(CLOCK_HELP),
#ifdef HAVE_TOUCH_GESTURES
        .help_part = ui_tr(CLOCK_HELP_SWIPES),
#elif UI_TOUCH
        .help_part = ui_tr(CLOCK_HELP_ARROW),
#endif
    };

    ui_tr_all(texts, entries, count);
    return ui_app_menu(&menu);
}

/* ---- while Clock is open ---- */

static void timer_ran_out(int timer)
{
    sound_start(SOUND_TIMER);
    rb->backlight_on();
    /* an alarm that rings keeps the screen */
    if (!ringing_is_open())
        timers_show(timer);
    ui_say(timer_status(timer, 0));
}

static void set_poll_rate(void)
{
    static bool was_fast;
    bool fast = sound_is_any_on();

    if (fast != was_fast)
        ui_set_poll_rate(fast ? SOUND_POLL_HZ : IDLE_POLL_HZ);
    was_fast = fast;
}

static void keep_player_on(void)
{
    if (state_needs_player_on())
        rb->reset_poweroff_timer();
}

/* In place of poll() while a menu of Rockbox's or a question is open: what is
 * due rings from poll() once that has closed */
static bool needs_screen(void)
{
    keep_player_on();
    alarm_look();
    return alarm_is_due() || timer_is_due();
}

static void poll(void)
{
    int alarm = alarm_poll(), timer = timer_poll();

    keep_player_on();
    if (timer >= 0)
        timer_ran_out(timer);
    if (alarm >= 0)
        ringing_open(alarm);
    game_poll();
    sound_poll();
    set_poll_rate();
}

static void leave(enum plugin_status status)
{
    if (alarm_is_armed() && status == PLUGIN_GOTO_WPS)
        clock_warn_of_alarms();
    ringing_abandon();
    alarm_miss_due();
    game_pause(true);
    state_save();
    backlight_use_settings();
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_app clock_app = {
        .name = "clock", .first = &dashboard_screen,
        .texts = &clockapp_texts,
        .poll = poll, .poll_hz = IDLE_POLL_HZ, .leave = leave,
        .own_backlight = true,
    };
    enum plugin_status status;
    bool alarms_read;

    (void)parameter;
    alarms_read = state_load();
    ui_texts_load(clock_app.texts);
    if (!alarms_read)
        ui_splash(4 * HZ, ui_tr(CLOCK_UNREAD));
    clock_set_backlight();
    ui_close_menus_when(needs_screen);
    status = ui_run(&clock_app);
    ui_close_menus_when(NULL);
    return leave_for_music ? PLUGIN_GOTO_WPS : status;
}
