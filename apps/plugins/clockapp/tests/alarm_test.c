/* SPDX-License-Identifier: GPL-2.0-or-later */
/* When alarms ring. Every time and weekday here is from a calendar, not from
 * the code. */
#include "../../testing/check.h"
#include "player.h"
#include "../alarms.c"

enum { MONDAY = 1 << 0, WEDNESDAY = 1 << 2, SATURDAY = 1 << 5,
       SUNDAY = 1 << 6, ONCE = 0 };

/* ---- what the tests say ---- */

static void open_clock_with_no_alarms(void)
{
    memset(&state, 0, sizeof(state));
    last_look = 0;
    due = 0;
    alarm_poll();
}

static void clock_app_opened_at(const char *time)
{
    set_clock(time);
    open_clock_with_no_alarms();
}

static int add(int hour, int minute, int days)
{
    int index = alarm_add();

    state.alarms[index].hour = hour;
    state.alarms[index].minute = minute;
    state.alarms[index].days = days;
    return index;
}

/* Lets the time go by until an alarm rings: which, and when */
static const char *next_ring_within(int seconds)
{
    static char text[80];

    for (int i = 0; i <= seconds; i++) {
        int alarm = alarm_poll();
        if (alarm >= 0) {
            snprintf(text, sizeof(text), "%d at %s", alarm, clock_text());
            return text;
        }
        pass(1);
    }
    return "none";
}

static const char *next_ring(void)
{
    return next_ring_within(8 * DAYS);
}

/* It rings, and is stopped */
static const char *ring_and_stop(void)
{
    const char *ring = next_ring();

    if (ring[0] != 'n')
        alarm_stop(ring[0] - '0');
    return ring;
}

/* ---- midnight and the calendar ---- */

static void test_midnight(void)
{
    clock_app_opened_at("Wed 2026-12-23 23:58:30");
    add(0, 0, ONCE);
    CHECK_TEXT(ring_and_stop(), "0 at Thu 2026-12-24 00:00:00");
    CHECK_TEXT(next_ring(), "none");

    clock_app_opened_at("Wed 2026-12-23 23:58:30");
    add(23, 59, EVERY_DAY);
    CHECK_TEXT(ring_and_stop(), "0 at Wed 2026-12-23 23:59:00");
    CHECK_TEXT(ring_and_stop(), "0 at Thu 2026-12-24 23:59:00");
}

static void test_time_of_day_already_past(void)
{
    clock_app_opened_at("Wed 2026-12-23 07:00:20");
    add(7, 0, ONCE);
    CHECK_TEXT(ring_and_stop(), "0 at Thu 2026-12-24 07:00:00");
}

static void test_weekdays(void)
{
    clock_app_opened_at("Fri 2026-12-18 08:00:00");
    add(7, 0, WORKDAYS);
    CHECK_TEXT(ring_and_stop(), "0 at Mon 2026-12-21 07:00:00");
    CHECK_TEXT(ring_and_stop(), "0 at Tue 2026-12-22 07:00:00");

    clock_app_opened_at("Fri 2026-12-18 08:00:00");
    add(9, 30, WEEKEND);
    CHECK_TEXT(ring_and_stop(), "0 at Sat 2026-12-19 09:30:00");
    CHECK_TEXT(ring_and_stop(), "0 at Sun 2026-12-20 09:30:00");
    CHECK_TEXT(ring_and_stop(), "0 at Sat 2026-12-26 09:30:00");

    clock_app_opened_at("Wed 2026-12-23 12:00:00");
    add(12, 0, WEDNESDAY);
    CHECK_TEXT(ring_and_stop(), "0 at Wed 2026-12-30 12:00:00");

    clock_app_opened_at("Sun 2026-12-20 23:59:59");
    add(0, 0, MONDAY);
    CHECK_TEXT(ring_and_stop(), "0 at Mon 2026-12-21 00:00:00");
}

static void test_ends_of_months_and_years(void)
{
    clock_app_opened_at("Thu 2026-12-31 12:00:00");
    add(6, 30, EVERY_DAY);
    CHECK_TEXT(ring_and_stop(), "0 at Fri 2027-01-01 06:30:00");

    clock_app_opened_at("Sun 2027-02-28 12:00:00");
    add(6, 30, EVERY_DAY);
    CHECK_TEXT(ring_and_stop(), "0 at Mon 2027-03-01 06:30:00");

    clock_app_opened_at("Mon 2028-02-28 12:00:00");
    add(6, 30, EVERY_DAY);
    CHECK_TEXT(ring_and_stop(), "0 at Tue 2028-02-29 06:30:00");
    CHECK_TEXT(ring_and_stop(), "0 at Wed 2028-03-01 06:30:00");

    /* the last year Clock can be set to */
    clock_app_opened_at("Wed 2099-12-30 12:00:00");
    add(6, 30, EVERY_DAY);
    CHECK_TEXT(ring_and_stop(), "0 at Thu 2099-12-31 06:30:00");
}

/* The core counts seconds in 32 bits, which are full on 19 January 2038 */
static void test_2038(void)
{
    clock_app_opened_at("Mon 2038-01-18 12:00:00");
    add(6, 30, EVERY_DAY);
    CHECK_TEXT(ring_and_stop(), "0 at Tue 2038-01-19 06:30:00");
    CHECK_TEXT(ring_and_stop(), "0 at Wed 2038-01-20 06:30:00");
    CHECK_TEXT(ring_and_stop(), "0 at Thu 2038-01-21 06:30:00");
}

/* ---- the clock is set ---- */

static void test_clock_is_set_forward(void)
{
    clock_app_opened_at("Wed 2026-12-23 06:00:00");
    add(7, 0, EVERY_DAY);
    pass(1);
    alarm_poll();
    set_clock("Wed 2026-12-23 08:00:00");
    CHECK_TEXT(ring_and_stop(), "0 at Thu 2026-12-24 07:00:00");

    /* a clock put right by minutes: the alarm would be missed */
    clock_app_opened_at("Wed 2026-12-23 06:55:00");
    add(7, 0, EVERY_DAY);
    pass(1);
    alarm_poll();
    set_clock("Wed 2026-12-23 07:02:00");
    CHECK_TEXT(ring_and_stop(), "0 at Wed 2026-12-23 07:02:00");
    CHECK_TEXT(ring_and_stop(), "0 at Thu 2026-12-24 07:00:00");
}

static void test_clock_is_set_back(void)
{
    clock_app_opened_at("Wed 2026-12-23 06:59:00");
    add(7, 0, EVERY_DAY);
    CHECK_TEXT(ring_and_stop(), "0 at Wed 2026-12-23 07:00:00");
    set_clock("Wed 2026-12-23 06:00:00");
    CHECK_TEXT(ring_and_stop(), "0 at Wed 2026-12-23 07:00:00");

    clock_app_opened_at("Wed 2026-12-23 09:00:00");
    add(7, 0, WORKDAYS);
    set_clock("Sat 2026-12-19 06:00:00");
    CHECK_TEXT(ring_and_stop(), "0 at Mon 2026-12-21 07:00:00");
}

static void test_clock_that_is_not_set(void)
{
    int32_t seconds;

    forget_the_time();
    open_clock_with_no_alarms();
    add(0, 5, EVERY_DAY);
    CHECK(!alarm_is_armed());
    CHECK_NUMBER(alarm_next(&seconds), -1);
    CHECK_TEXT(next_ring(), "none");
    set_clock("Wed 2026-12-23 06:00:00");
    CHECK(alarm_is_armed());
    CHECK_TEXT(ring_and_stop(), "0 at Thu 2026-12-24 00:05:00");
}

/* ---- several, and looks that come late ---- */

static void test_two_at_the_same_minute(void)
{
    clock_app_opened_at("Wed 2026-12-23 06:00:00");
    add(7, 0, ONCE);
    add(7, 0, EVERY_DAY);
    add(7, 1, ONCE);
    CHECK_TEXT(ring_and_stop(), "0 at Wed 2026-12-23 07:00:00");
    CHECK_TEXT(ring_and_stop(), "1 at Wed 2026-12-23 07:00:00");
    CHECK_TEXT(ring_and_stop(), "2 at Wed 2026-12-23 07:01:00");
    CHECK_TEXT(ring_and_stop(), "1 at Thu 2026-12-24 07:00:00");
}

/* Nothing looks at the clock while one of Rockbox's screens is open */
static void test_late_look(void)
{
    clock_app_opened_at("Wed 2026-12-23 23:55:00");
    add(23, 58, WEDNESDAY);
    add(0, 1, MONDAY);
    add(0, 1, ONCE);
    pass(10 * MINUTES);
    CHECK_TEXT(ring_and_stop(), "0 at Thu 2026-12-24 00:05:00");
    CHECK_TEXT(ring_and_stop(), "2 at Thu 2026-12-24 00:05:00");
    CHECK_TEXT(ring_and_stop(), "1 at Mon 2026-12-28 00:01:00");
}

/* A menu is open: Clock looks at the clock but can't ring */
static void look_for(int seconds)
{
    for (int i = 0; i < seconds; i++) {
        pass(1);
        alarm_look();
    }
}

static void test_due_while_a_menu_is_open(void)
{
    clock_app_opened_at("Wed 2026-12-23 06:00:00");
    add(7, 0, ONCE);
    add(7, 30, EVERY_DAY);
    look_for(1 * HOURS - 1);
    CHECK(!alarm_is_due());
    look_for(1);
    CHECK(alarm_is_due());

    /* however long the menu stays */
    look_for(2 * HOURS);
    CHECK(alarm_is_due());
    CHECK_TEXT(ring_and_stop(), "0 at Wed 2026-12-23 09:00:00");
    CHECK_TEXT(ring_and_stop(), "1 at Wed 2026-12-23 09:00:00");
    CHECK(!alarm_is_due());
    CHECK(!alarm_any_missed());
    CHECK_TEXT(ring_and_stop(), "1 at Thu 2026-12-24 07:30:00");
}

static void test_snooze_ends_while_a_menu_is_open(void)
{
    clock_app_opened_at("Wed 2026-12-23 06:59:00");
    add(7, 0, ONCE);
    next_ring();
    alarm_snooze(0);
    look_for(10 * MINUTES - 1);
    CHECK(!alarm_is_due());
    look_for(1);
    CHECK(alarm_is_due());
}

static void test_switched_off_or_deleted_while_due(void)
{
    clock_app_opened_at("Wed 2026-12-23 06:00:00");
    add(7, 0, ONCE);
    add(7, 0, ONCE);
    add(7, 0, ONCE);
    CHECK_TEXT(ring_and_stop(), "0 at Wed 2026-12-23 07:00:00");
    state.alarms[1].on = 0;
    alarm_delete(2);
    CHECK_TEXT(next_ring(), "none");
}

/* ---- snooze ---- */

static void test_snooze(void)
{
    clock_app_opened_at("Wed 2026-12-23 06:00:00");
    add(7, 0, ONCE);
    CHECK_TEXT(next_ring(), "0 at Wed 2026-12-23 07:00:00");
    pass(40);
    alarm_snooze(0);
    CHECK_TEXT(next_ring(), "0 at Wed 2026-12-23 07:10:40");
    alarm_snooze(0);
    CHECK_TEXT(ring_and_stop(), "0 at Wed 2026-12-23 07:20:40");
    CHECK_TEXT(next_ring(), "none");
}

static void test_snooze_over_midnight(void)
{
    int hour, minute;

    clock_app_opened_at("Mon 2026-12-28 23:54:00");
    add(23, 55, MONDAY);
    CHECK_TEXT(next_ring(), "0 at Mon 2026-12-28 23:55:00");
    alarm_snooze(0);
    alarm_ring_time(0, &hour, &minute);
    CHECK_NUMBER(hour, 0);
    CHECK_NUMBER(minute, 5);
    /* though it isn't Monday any more */
    CHECK_TEXT(ring_and_stop(), "0 at Tue 2026-12-29 00:05:00");
    alarm_ring_time(0, &hour, &minute);
    CHECK_NUMBER(hour, 23);
    CHECK_NUMBER(minute, 55);
    CHECK_TEXT(ring_and_stop(), "0 at Mon 2027-01-04 23:55:00");
}

/* Ten minutes are ten minutes, whatever the clock is set to meanwhile */
static void test_clock_is_set_during_a_snooze(void)
{
    clock_app_opened_at("Sun 2026-10-25 02:30:00");
    add(2, 40, ONCE);
    next_ring();
    alarm_snooze(0);
    pass(4 * MINUTES);
    alarm_poll();
    set_clock("Sun 2026-10-25 01:44:00");
    CHECK_TEXT(ring_and_stop(), "0 at Sun 2026-10-25 01:50:00");

    clock_app_opened_at("Sun 2026-03-29 01:30:00");
    add(1, 40, ONCE);
    next_ring();
    alarm_snooze(0);
    pass(4 * MINUTES);
    alarm_poll();
    set_clock("Sun 2026-03-29 02:44:00");
    CHECK_TEXT(ring_and_stop(), "0 at Sun 2026-03-29 02:50:00");
}

/* ---- Clock is closed meanwhile ---- */

static void close_clock_for(int seconds)
{
    state_save();
    pass(seconds);
    last_look = 0;
    due = 0;
}

static void open_clock_again(void)
{
    CHECK_NUMBER(alarm_poll(), -1);
}

static void test_missed_while_closed(void)
{
    clock_app_opened_at("Wed 2026-12-23 06:00:00");
    add(7, 0, EVERY_DAY);
    add(9, 0, EVERY_DAY);
    add(7, 30, ONCE);
    close_clock_for(2 * HOURS);
    open_clock_again();
    CHECK(state.alarms[0].missed);
    CHECK(!state.alarms[1].missed);
    CHECK(state.alarms[2].missed);
    CHECK(!state.alarms[2].on);
    CHECK_TEXT(ring_and_stop(), "1 at Wed 2026-12-23 09:00:00");

    /* that it was missed is known until it rings again */
    CHECK(state.alarms[0].missed);
    CHECK_TEXT(ring_and_stop(), "0 at Thu 2026-12-24 07:00:00");
    CHECK(!state.alarms[0].missed);
}

static void test_snooze_ends_while_closed(void)
{
    clock_app_opened_at("Wed 2026-12-23 06:59:00");
    add(7, 0, ONCE);
    next_ring();
    alarm_snooze(0);
    close_clock_for(2 * HOURS);
    CHECK_TEXT(next_ring(), "none");
    CHECK(state.alarms[0].missed);
}

static void test_not_missed(void)
{
    /* it rang, and was stopped, before Clock was closed */
    clock_app_opened_at("Wed 2026-12-23 06:59:00");
    add(7, 0, EVERY_DAY);
    CHECK_TEXT(ring_and_stop(), "0 at Wed 2026-12-23 07:00:00");
    close_clock_for(2 * HOURS);
    open_clock_again();
    CHECK(!alarm_any_missed());

    /* it is off, or for another day */
    clock_app_opened_at("Wed 2026-12-23 06:00:00");
    add(7, 0, SATURDAY);
    state.alarms[add(7, 0, EVERY_DAY)].on = 0;
    close_clock_for(2 * HOURS);
    open_clock_again();
    CHECK(!alarm_any_missed());

    /* the clock was set to past it */
    clock_app_opened_at("Wed 2026-12-23 06:00:00");
    add(7, 0, EVERY_DAY);
    set_clock("Wed 2026-12-23 08:00:00");
    open_clock_again();
    CHECK(!alarm_any_missed());
}

static void test_missed_in_a_long_absence(void)
{
    clock_app_opened_at("Wed 2026-12-23 06:00:00");
    add(7, 0, WEDNESDAY);
    add(7, 0, SATURDAY);
    close_clock_for(100 * DAYS);
    open_clock_again();
    CHECK(state.alarms[0].missed);
    CHECK(state.alarms[1].missed);
}

/* Something kept Clock from looking, and it isn't that the clock was set */
static void test_missed_by_a_very_late_look(void)
{
    clock_app_opened_at("Wed 2026-12-23 06:00:00");
    add(7, 0, ONCE);
    pass(76 * MINUTES);
    CHECK_TEXT(next_ring_within(1 * HOURS), "none");
    CHECK(state.alarms[0].missed);
}

static void test_nobody_answers(void)
{
    clock_app_opened_at("Wed 2026-12-23 06:00:00");
    add(7, 0, ONCE);
    next_ring();
    alarm_miss(0);
    CHECK(state.alarms[0].missed);
    CHECK(!state.alarms[0].on);
    alarm_forget_missed();
    CHECK(!alarm_any_missed());
}

static void test_closed_while_due(void)
{
    clock_app_opened_at("Wed 2026-12-23 06:59:30");
    add(7, 0, EVERY_DAY);
    look_for(1 * MINUTES);
    alarm_miss_due();
    CHECK(state.alarms[0].missed);
    CHECK(!alarm_is_due());
}

static void test_snooze_goes_on_while_closed(void)
{
    clock_app_opened_at("Wed 2026-12-23 06:59:00");
    add(7, 0, ONCE);
    next_ring();
    alarm_snooze(0);
    close_clock_for(5 * MINUTES);
    CHECK_TEXT(ring_and_stop(), "0 at Wed 2026-12-23 07:10:00");
}

/* ---- what the screens say ---- */

static void test_next(void)
{
    int32_t seconds;

    clock_app_opened_at("Wed 2026-12-23 22:00:00");
    CHECK_NUMBER(alarm_next(&seconds), -1);
    add(7, 0, SATURDAY);
    add(6, 0, WORKDAYS);
    CHECK_NUMBER(alarm_next(&seconds), 1);
    CHECK_NUMBER(seconds, 8 * HOURS);
    state.alarms[1].on = 0;
    CHECK_NUMBER(alarm_next(&seconds), 0);
    CHECK_NUMBER(seconds, 2 * DAYS + 9 * HOURS);
    CHECK_NUMBER(alarm_once_weekday(&state.alarms[1]), 4);
    state.alarms[1].hour = 23;
    CHECK_NUMBER(alarm_once_weekday(&state.alarms[1]), 3);
}

/* What it says until the next one is when it rings, for any alarm */
static void test_next_is_when_it_rings(void)
{
    char wanted[80];
    int32_t seconds;

    srand(1);
    for (int i = 0; i < 300; i++) {
        clock_app_opened_at("Sat 2028-02-26 00:00:00");
        pass(rand() % (4 * DAYS));
        alarm_poll();
        for (int alarm = 0; alarm < 3; alarm++)
            add(rand() % 24, rand() % 60, rand() % 128);
        int next = alarm_next(&seconds);
        for (int32_t passed = 1; passed < seconds; passed++) {
            pass(1);
            CHECK_NUMBER(alarm_poll(), -1);
        }
        pass(1);
        snprintf(wanted, sizeof(wanted), "%d at %s", next, clock_text());
        CHECK_TEXT(next_ring_within(0), wanted);
    }
}

static void test_adding(void)
{
    clock_app_opened_at("Wed 2026-12-23 23:57:00");
    CHECK_NUMBER(alarm_add(), 0);
    CHECK_NUMBER(state.alarms[0].hour, 0);
    CHECK_NUMBER(state.alarms[0].minute, 0);
    set_clock("Wed 2026-12-23 09:40:00");
    CHECK_NUMBER(alarm_add(), 1);
    CHECK_NUMBER(state.alarms[1].hour, 9);
    CHECK_NUMBER(state.alarms[1].minute, 45);
    while (alarm_has_room())
        alarm_add();
    CHECK_NUMBER(alarm_add(), -1);
    alarm_delete(3);
    CHECK_NUMBER(alarm_add(), 3);
    alarm_delete_all();
    CHECK(!alarm_is_armed());
}

int main(void)
{
    test_midnight();
    test_time_of_day_already_past();
    test_weekdays();
    test_ends_of_months_and_years();
    test_2038();
    test_clock_is_set_forward();
    test_clock_is_set_back();
    test_clock_that_is_not_set();
    test_two_at_the_same_minute();
    test_late_look();
    test_due_while_a_menu_is_open();
    test_snooze_ends_while_a_menu_is_open();
    test_switched_off_or_deleted_while_due();
    test_snooze();
    test_snooze_over_midnight();
    test_clock_is_set_during_a_snooze();
    test_missed_while_closed();
    test_snooze_ends_while_closed();
    test_not_missed();
    test_missed_in_a_long_absence();
    test_missed_by_a_very_late_look();
    test_nobody_answers();
    test_closed_while_due();
    test_snooze_goes_on_while_closed();
    test_next();
    test_next_is_when_it_rings();
    test_adding();
    return check_result();
}
