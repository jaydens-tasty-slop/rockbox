/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The stopwatch and the timers, also while Clock is closed or the player is
 * off. Times are in centiseconds, as are the ticks. */
#include "../../testing/check.h"
#include "player.h"
#include "../alarms.h"
#include "../state.h"
#include "../stopwatch.h"
#include "../timers.h"

#define SECOND CS_PER_SECOND
#define MINUTE CS_PER_MINUTE
#define HOUR   CS_PER_HOUR

static void open_new_clock_app(const char *time)
{
    memset(&state, 0, sizeof(state));
    state.magic = 1;                    /* not a file it can read */
    state_save();
    set_clock(time);
    player_tick = 1000;
    state_load();
}

static void close_and_open(void)
{
    state_save();
    memset(&state, 0, sizeof(state));
    state_load();
}

static void close_and_switch_off_for(int seconds)
{
    state_save();
    memset(&state, 0, sizeof(state));
    switch_off_for(seconds);
    pass(5);                            /* it starts, and Clock is opened */
    state_load();
}

/* ---- the stopwatch ---- */

static void test_stopwatch(void)
{
    open_new_clock_app("Wed 2026-12-23 10:00:00");
    stopwatch_start();
    pass_ticks(1234);
    CHECK_NUMBER(stopwatch_value(), 1234);
    stopwatch_stop();
    pass(60);
    CHECK_NUMBER(stopwatch_value(), 1234);
    stopwatch_start();
    pass_ticks(1);
    CHECK_NUMBER(stopwatch_value(), 1235);
    stopwatch_reset();                  /* not while it runs */
    CHECK_NUMBER(stopwatch_value(), 1235);
    stopwatch_stop();
    stopwatch_reset();
    CHECK_NUMBER(stopwatch_value(), 0);
}

static void test_laps(void)
{
    int32_t shortest, longest;

    open_new_clock_app("Wed 2026-12-23 10:00:00");
    stopwatch_start();
    pass(10);
    stopwatch_lap();
    pass(7);
    stopwatch_lap();
    pass(20);
    stopwatch_lap();
    CHECK_NUMBER(stopwatch_laps_kept(), 3);
    CHECK_NUMBER(stopwatch_lap_time(1), 10 * SECOND);
    CHECK_NUMBER(stopwatch_lap_time(2), 7 * SECOND);
    CHECK_NUMBER(stopwatch_lap_time(3), 20 * SECOND);
    CHECK_NUMBER(stopwatch_lap_end(3), 37 * SECOND);
    stopwatch_lap_extremes(&shortest, &longest);
    CHECK_NUMBER(shortest, 7 * SECOND);
    CHECK_NUMBER(longest, 20 * SECOND);
}

/* Lap n takes n seconds */
static void test_more_laps_than_are_kept(void)
{
    int32_t shortest, longest;

    open_new_clock_app("Wed 2026-12-23 10:00:00");
    stopwatch_start();
    for (int lap = 1; lap <= 100; lap++) {
        pass(lap);
        stopwatch_lap();
    }
    CHECK_NUMBER(stopwatch_laps_kept(), 63);
    for (int lap = 38; lap <= 100; lap++)
        CHECK_NUMBER(stopwatch_lap_time(lap), lap * SECOND);
    stopwatch_lap_extremes(&shortest, &longest);
    CHECK_NUMBER(shortest, 38 * SECOND);
    CHECK_NUMBER(longest, 100 * SECOND);
}

/* ---- timers ---- */

/* Seconds until one runs out: -1, none did */
static int seconds_until_one_rings(int longest)
{
    for (int seconds = 0; seconds <= longest; seconds++) {
        if (timer_poll() >= 0)
            return seconds;
        pass(1);
    }
    return -1;
}

static void test_timer(void)
{
    open_new_clock_app("Wed 2026-12-23 23:59:30");
    int timer = timer_add(90 * SECOND);

    CHECK_NUMBER(timer_left(timer), 90 * SECOND);
    CHECK_NUMBER(timer_permille(timer, 90 * SECOND), 1000);
    CHECK_NUMBER(timer_permille(timer, 45 * SECOND), 500);
    CHECK_NUMBER(seconds_until_one_rings(1000), 90);
    CHECK_TEXT(clock_text(), "Thu 2026-12-24 00:01:00");
    CHECK_NUMBER(seconds_until_one_rings(1000), -1);
    CHECK_NUMBER(timer_left(timer), -1001 * SECOND);
}

static void test_timer_to_the_tick(void)
{
    open_new_clock_app("Wed 2026-12-23 10:00:00");
    int timer = timer_add(1 * SECOND);

    pass_ticks(99);
    CHECK_NUMBER(timer_poll(), -1);
    CHECK_TEXT(timer_status(timer, timer_left(timer)), "Running");
    pass_ticks(1);
    CHECK_NUMBER(timer_poll(), timer);
    CHECK_TEXT(timer_status(timer, timer_left(timer)), "Time's up");
}

static void test_paused_and_extended_timer(void)
{
    open_new_clock_app("Wed 2026-12-23 10:00:00");
    int timer = timer_add(60 * SECOND);

    pass(20);
    timer_pause(timer);
    CHECK_NUMBER(seconds_until_one_rings(500), -1);
    timer_resume(timer);
    CHECK_NUMBER(seconds_until_one_rings(500), 40);
    pass(5);
    timer_extend(timer, 60 * SECOND);
    CHECK_NUMBER(seconds_until_one_rings(500), 55);
    timer_restart(timer);
    CHECK_NUMBER(seconds_until_one_rings(500), 120);
}

static void test_several_timers(void)
{
    open_new_clock_app("Wed 2026-12-23 10:00:00");
    int tea = timer_add(180 * SECOND), egg = timer_add(60 * SECOND);
    int bread = timer_add(60 * SECOND), cake = timer_add(3600 * SECOND);

    CHECK_NUMBER(timer_add(60 * SECOND), -1);
    CHECK_NUMBER(timer_count(), 4);
    CHECK_NUMBER(timer_soonest(), egg);
    pass(60);
    CHECK_NUMBER(timer_poll(), egg);
    CHECK_NUMBER(timer_poll(), bread);
    CHECK_NUMBER(timer_poll(), -1);
    timer_cancel(egg);
    timer_cancel(bread);
    timer_pause(tea);
    CHECK_NUMBER(timer_soonest(), cake);    /* before one that is paused */
    timer_cancel_all();
    CHECK_NUMBER(timer_count(), 0);
    CHECK_NUMBER(timer_soonest(), -1);
}

/* ---- the ticks are 32 bits, which last 497 days ---- */

static void test_ticks_wrap(void)
{
    static const long before_wrap[] = { 0x7fffffff - 5 * HZ, -5 * HZ };

    for (int i = 0; i < 2; i++) {
        open_new_clock_app("Wed 2026-12-23 10:00:00");
        player_tick = before_wrap[i];
        stopwatch_start();
        timer_add(10 * SECOND);
        CHECK_NUMBER(seconds_until_one_rings(100), 10);
        CHECK_NUMBER(stopwatch_value(), 10 * SECOND);
    }
}

/* ---- Clock is closed ---- */

static void test_closed_and_opened(void)
{
    open_new_clock_app("Wed 2026-12-23 10:00:00");
    stopwatch_start();
    int short_timer = timer_add(5 * MINUTE), long_timer = timer_add(HOUR);

    pass_ticks(150);
    state_save();
    memset(&state, 0, sizeof(state));
    pass(20 * MINUTES);
    state_load();
    CHECK_NUMBER(stopwatch_value(), 20 * MINUTE + 150);
    CHECK_NUMBER(timer_left(long_timer), 40 * MINUTE - 150);
    /* it is over, and doesn't ring now */
    CHECK_NUMBER(timer_left(short_timer), -15 * MINUTE - 150);
    CHECK_NUMBER(timer_poll(), -1);
}

static void test_what_is_stopped_is_kept(void)
{
    open_new_clock_app("Wed 2026-12-23 10:00:00");
    stopwatch_start();
    pass(5);
    stopwatch_lap();
    pass(4);
    stopwatch_stop();
    int timer = timer_add(60 * SECOND);
    pass(10);
    timer_pause(timer);
    close_and_switch_off_for(3 * HOURS);
    CHECK(!stopwatch_is_running());
    CHECK_NUMBER(stopwatch_value(), 9 * SECOND);
    CHECK_NUMBER(stopwatch_lap_time(1), 5 * SECOND);
    CHECK_NUMBER(timer_left(timer), 50 * SECOND);
    CHECK(!timer_is_running(timer));
}

/* ---- the player was off: 5 seconds to start are part of it ---- */

static void test_player_was_off(void)
{
    open_new_clock_app("Wed 2026-12-23 23:00:00");
    stopwatch_start();
    int timer = timer_add(3 * HOUR);
    pass(10 * MINUTES);
    close_and_switch_off_for(2 * HOURS);
    CHECK(stopwatch_is_running());
    CHECK_NUMBER(stopwatch_value(), 130 * MINUTE + 5 * SECOND);
    CHECK_NUMBER(timer_left(timer), 50 * MINUTE - 5 * SECOND);
    CHECK_NUMBER(seconds_until_one_rings(HOURS), 50 * 60 - 5);
}

static void test_player_was_off_twice(void)
{
    open_new_clock_app("Wed 2026-12-23 10:00:00");
    stopwatch_start();
    pass(60);
    close_and_switch_off_for(100);
    pass(60);
    close_and_switch_off_for(100);
    CHECK_NUMBER(stopwatch_value(), (60 + 105 + 60 + 105) * SECOND);
}

/* It can't tell how long it was off: the time stands still meanwhile */
static void test_player_forgets_the_time(void)
{
    open_new_clock_app("Wed 2026-12-23 10:00:00");
    stopwatch_start();
    int timer = timer_add(HOUR);
    pass(600);
    state_save();
    switch_off_for(1000);
    forget_the_time();
    state_load();
    CHECK(!stopwatch_is_running());
    CHECK_NUMBER(stopwatch_value(), 10 * MINUTE);
    CHECK_NUMBER(timer_left(timer), 50 * MINUTE);
    CHECK_NUMBER(state.time_lost_once, 1);
}

/* ---- the clock is set while they run ---- */

static void test_clock_is_set_while_running(void)
{
    open_new_clock_app("Wed 2026-12-23 10:00:00");
    stopwatch_start();
    int timer = timer_add(HOUR);
    pass(60);
    set_clock("Wed 2026-12-23 16:00:00");
    pass(60);
    CHECK_NUMBER(stopwatch_value(), 2 * MINUTE);
    CHECK_NUMBER(timer_left(timer), 58 * MINUTE);
    close_and_open();
    CHECK_NUMBER(stopwatch_value(), 2 * MINUTE);
    close_and_switch_off_for(115);
    CHECK_NUMBER(stopwatch_value(), 4 * MINUTE);
    CHECK_NUMBER(timer_left(timer), 56 * MINUTE);
}

/* No time runs backwards, or for months */
static void test_clock_is_wrong_after_a_restart(void)
{
    open_new_clock_app("Wed 2026-12-23 10:00:00");
    stopwatch_start();
    pass(60);
    state_save();
    switch_off_for(10);
    set_clock("Wed 2026-12-23 09:00:00");
    state_load();
    CHECK_NUMBER(stopwatch_value(), 1 * MINUTE);

    open_new_clock_app("Wed 2026-12-23 10:00:00");
    int timer = timer_add(HOUR);
    pass(60);
    state_save();
    switch_off_for(10);
    set_clock("Thu 2027-12-23 10:00:00");
    state_load();
    CHECK(timer_left(timer) < 0);
}

/* ---- damaged files ---- */

static void save_a_full_clock(void)
{
    open_new_clock_app("Wed 2026-12-23 10:00:00");
    for (int i = 0; i < MAX_ALARMS; i++)
        state.alarms[i] = (struct alarm){ .used = 1, .on = 1, .hour = i,
                                          .minute = 30, .days = 1 };
    state.face.mode = FACE_BINARY;
    state.game.players = 4;
    state.stopwatch.laps = 3;
    state.last_duration = 7 * MINUTE;
}

/* All but the alarm `bad`; -1: all */
static void check_alarms(int bad)
{
    for (int i = 0; i < MAX_ALARMS; i++) {
        CHECK_NUMBER(state.alarms[i].used, i != bad);
        CHECK_NUMBER(state.alarms[i].hour, i == bad ? 0 : i);
        CHECK_NUMBER(state.alarms[i].minute, i == bad ? 0 : 30);
    }
}

static void test_whole_file_is_kept(void)
{
    save_a_full_clock();
    close_and_open();
    check_alarms(-1);
    CHECK_NUMBER(state.face.mode, FACE_BINARY);
    CHECK_NUMBER(state.game.players, 4);
    CHECK_NUMBER(state.stopwatch.laps, 3);
    CHECK_NUMBER(state.last_duration, 7 * MINUTE);
}

static void test_bad_alarm_is_left_out(void)
{
    save_a_full_clock();
    state.alarms[3].hour = 24;
    close_and_open();
    check_alarms(3);
    CHECK_NUMBER(state.game.players, 4);
    save_a_full_clock();
    state.alarms[7].minute = 60;
    close_and_open();
    check_alarms(7);
}

static void test_bad_parts_begin_anew(void)
{
    save_a_full_clock();
    state.face.look[FACE_BINARY] = 3;
    state.game.players = 0;
    state.stopwatch.laps = -1;
    close_and_open();
    check_alarms(-1);
    CHECK_NUMBER(state.face.mode, FACE_DIGITAL);
    CHECK_NUMBER(state.face.show_seconds, 1);
    CHECK_NUMBER(state.game.players, 2);
    CHECK_NUMBER(state.game.total, 5 * MINUTE);
    CHECK_NUMBER(state.stopwatch.laps, 0);
    CHECK_NUMBER(state.last_duration, 7 * MINUTE);
}

static void test_other_file_gives_a_new_clock(void)
{
    uint32_t *const heads[] = { &state.magic, &state.version, &state.size };

    for (unsigned i = 0; i < ARRAYLEN(heads); i++) {
        save_a_full_clock();
        ++*heads[i];
        close_and_open();
        CHECK_NUMBER(state.alarms[0].used, 0);
        CHECK_NUMBER(state.last_duration, 5 * MINUTE);
        CHECK_NUMBER(state.game.players, 2);
    }
}

int main(void)
{
    test_stopwatch();
    test_laps();
    test_more_laps_than_are_kept();
    test_timer();
    test_timer_to_the_tick();
    test_paused_and_extended_timer();
    test_several_timers();
    test_ticks_wrap();
    test_closed_and_opened();
    test_what_is_stopped_is_kept();
    test_player_was_off();
    test_player_was_off_twice();
    test_player_forgets_the_time();
    test_clock_is_set_while_running();
    test_clock_is_wrong_after_a_restart();
    test_whole_file_is_kept();
    test_bad_alarm_is_left_out();
    test_bad_parts_begin_anew();
    test_other_file_gives_a_new_clock();
    return check_result();
}
