/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Frames a second, for pictures that take a number of ticks to draw */
#include "../../testing/check.h"
#include "../pacing.h"

/* The rate after a picture was shown for so long. A frame comes when it is
 * due, or as soon as the one before is done. */
static int rate_after(int seconds, int ticks_to_draw)
{
    for (int ticks = 0; ticks < seconds * HZ;) {
        int due = HZ / pacing_rate();
        int elapsed = due > ticks_to_draw ? due : ticks_to_draw;
        pacing_frame(elapsed);
        ticks += elapsed;
    }
    return pacing_rate();
}

static void test_a_quick_picture(void)
{
    pacing_restart();
    CHECK_NUMBER(rate_after(60, 1), 33);
}

/* Most of it is waiting for the LCD: that is no reason to draw less often */
static void test_a_picture_that_is_just_in_time(void)
{
    pacing_restart();
    CHECK_NUMBER(rate_after(60, 3), 33);
}

static void test_a_slow_picture_leaves_room(void)
{
    pacing_restart();
    CHECK_NUMBER(rate_after(10, 6), 20);
}

/* Slower than that and the CPU would slow down too */
static void test_the_slowest_rate(void)
{
    pacing_restart();
    CHECK_NUMBER(rate_after(60, 20), 16);
}

static void test_a_new_picture_starts_afresh(void)
{
    pacing_restart();
    rate_after(60, 20);
    pacing_restart();
    CHECK_NUMBER(pacing_rate(), 33);
}

static void test_a_short_delay_is_soon_forgotten(void)
{
    pacing_restart();
    rate_after(2, 5);
    CHECK_NUMBER(rate_after(20, 1), 33);
}

int main(void)
{
    test_a_quick_picture();
    test_a_picture_that_is_just_in_time();
    test_a_slow_picture_leaves_room();
    test_the_slowest_rate();
    test_a_new_picture_starts_afresh();
    test_a_short_delay_is_soon_forgotten();
    return check_result();
}
