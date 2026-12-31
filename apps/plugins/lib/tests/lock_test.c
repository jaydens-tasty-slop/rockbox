/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A player that is locked with its screen out: which screens pause, and what
 * they are told afterwards */
#include "../../testing/check.h"
#include "../ui/ui_internal.h"

static volatile long tick;
static bool is_locked, keeps_running;

static void keep_running(bool on) { keeps_running = on; }
static bool ask_if_locked(void) { return is_locked; }
const struct lock_api lock_api = { &tick, keep_running, ask_if_locked };

/* ---- the rest of the library ---- */

static const struct ui_screen *current;
static int forgotten, rates_begun;

const struct ui_screen *ui_current(void) { return current; }
void ui_forget_presses(void) { forgotten++; }
void ui_input_after_core_screen(void) {}
void ui_ticks_from_now(void) { rates_begun++; }
void ui_redraw(void) {}

/* ---- the tests ---- */

static long told;
static int times_told;
static bool against_the_computer;

static void resumed(long ticks) { told = ticks; times_told++; }
static bool may_pause(void) { return against_the_computer; }

static const struct ui_screen plain, game = {
    .pauses_locked = ui_always, .resumed = resumed,
}, match = {
    .pauses_locked = may_pause, .resumed = resumed,
}, quiet_game = { .pauses_locked = ui_always };

static void set_locked(bool on)
{
    is_locked = on;
    ui_lock_look();
}

/* Locked for `ticks` on this screen: does it pause? */
static bool pauses(const struct ui_screen *screen, long ticks)
{
    bool paused;

    current = screen;
    told = times_told = forgotten = rates_begun = 0;
    ui_lock_init();
    CHECK(keeps_running);
    ui_lock_look();
    CHECK(!ui_is_paused());
    set_locked(true);
    CHECK_NUMBER(forgotten, 1);
    paused = ui_is_paused();
    tick += ticks;
    ui_lock_look();
    CHECK(ui_is_paused() == paused);
    CHECK_NUMBER(times_told, 0);
    set_locked(false);
    CHECK(!ui_is_paused());
    CHECK_NUMBER(rates_begun, paused);
    ui_lock_look();
    CHECK(times_told <= 1);
    return paused;
}

static void test_another_screen_shows(void)
{
    current = &game;
    times_told = 0;
    ui_lock_init();
    set_locked(true);
    current = &plain;                   /* an alarm's */
    CHECK(!ui_is_paused());
    tick += 7;
    set_locked(false);
    CHECK_NUMBER(times_told, 1);        /* the game under it still hears */
    CHECK_NUMBER(told, 7);
}

int main(void)
{
    CHECK(!pauses(&plain, 500));
    CHECK_NUMBER(times_told, 0);
    CHECK(pauses(&game, 500));
    CHECK_NUMBER(told, 500);
    CHECK(pauses(&quiet_game, 500));
    against_the_computer = false;
    CHECK(!pauses(&match, 500));
    CHECK_NUMBER(times_told, 0);
    against_the_computer = true;
    CHECK(pauses(&match, 90000));
    CHECK_NUMBER(told, 90000);
    test_another_screen_shows();
    return check_result();
}
