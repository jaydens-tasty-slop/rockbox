/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "sleep_timer.h"

#define MINUTE          (60 * HZ)
#define LONGEST_DIMMING (10 * MINUTE)   /* at most half of the time */

static long duration;                   /* ticks; 0: off */
static long ends_at;

void sleep_timer_start(int minutes)
{
    duration = minutes * MINUTE;
    sleep_timer_restart();
}

void sleep_timer_restart(void)
{
    ends_at = *rb->current_tick + duration;
}

bool sleep_timer_is_on(void)
{
    return duration > 0;
}

static long time_left(void)
{
    return MAX(ends_at - *rb->current_tick, 0);
}

bool sleep_timer_is_over(void)
{
    return sleep_timer_is_on() && time_left() == 0;
}

int sleep_timer_minutes_left(void)
{
    return (time_left() + MINUTE - 1) / MINUTE;
}

int sleep_timer_light(void)
{
    long dimming = MIN(LONGEST_DIMMING, duration / 2);

    if (!sleep_timer_is_on() || time_left() >= dimming)
        return 100;
    return time_left() / (dimming / 100);
}
