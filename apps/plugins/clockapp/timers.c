/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "timers.h"
#include "clock.h"

bool timer_is_used(int index)
{
    return state.timers[index].used;
}

bool timer_is_running(int index)
{
    return state.timers[index].used && state.timers[index].time.running;
}

const char *timer_status(int index, int32_t left)
{
    if (left <= 0)
        return ui_tr(CLOCK_TIME_UP);
    return ui_tr(timer_is_running(index) ? CLOCK_RUNNING : CLOCK_PAUSED);
}

int timer_count(void)
{
    int count = 0;

    for (int i = 0; i < MAX_TIMERS; i++)
        if (timer_is_used(i))
            count++;
    return count;
}

bool timers_are_running(void)
{
    for (int i = 0; i < MAX_TIMERS; i++)
        if (timer_is_running(i))
            return true;
    return false;
}

/* ---- what can be done with one ---- */

static void start(int index)
{
    running_time_reset(&state.timers[index].time);
    running_time_start(&state.timers[index].time);
    state.timers[index].rang = 0;
    ui_log("timer start %d %d s", index,
           (int)state.timers[index].duration / CS_PER_SECOND);
}

int timer_add(int32_t duration)
{
    for (int i = 0; i < MAX_TIMERS; i++) {
        if (timer_is_used(i))
            continue;
        state.timers[i].used = 1;
        state.timers[i].duration = duration;
        state.last_duration = duration;
        start(i);
        return i;
    }
    return -1;
}

void timer_pause(int index)
{
    running_time_stop(&state.timers[index].time);
}

void timer_resume(int index)
{
    running_time_start(&state.timers[index].time);
}

void timer_restart(int index)
{
    start(index);
}

void timer_extend(int index, int32_t duration)
{
    state.timers[index].duration += duration;
    state.timers[index].rang = 0;
}

void timer_cancel(int index)
{
    memset(&state.timers[index], 0, sizeof(state.timers[index]));
    ui_log("timer stop %d", index);
}

void timer_cancel_all(void)
{
    for (int i = 0; i < MAX_TIMERS; i++)
        if (timer_is_used(i))
            timer_cancel(i);
}

/* ---- the time left ---- */

int32_t timer_left(int index)
{
    return state.timers[index].duration -
           running_time_value(&state.timers[index].time);
}

int timer_permille(int index, int32_t left)
{
    int32_t seconds = state.timers[index].duration / CS_PER_SECOND;

    if (left <= 0 || seconds <= 0)
        return 0;
    return MIN((left / CS_PER_SECOND) * 1000 / seconds, 1000);
}

/* A running one before a paused one, then the one with less time left */
static bool is_sooner(int index, int other)
{
    if (timer_is_running(index) != timer_is_running(other))
        return timer_is_running(index);
    return timer_left(index) < timer_left(other);
}

int timer_soonest(void)
{
    int soonest = -1;

    for (int i = 0; i < MAX_TIMERS; i++)
        if (timer_is_used(i) && (soonest < 0 || is_sooner(i, soonest)))
            soonest = i;
    return soonest;
}

/* One that has yet to ring, or -1 */
static int due_timer(void)
{
    for (int i = 0; i < MAX_TIMERS; i++)
        if (timer_is_running(i) && !state.timers[i].rang &&
            timer_left(i) <= 0)
            return i;
    return -1;
}

bool timer_is_due(void)
{
    return due_timer() >= 0;
}

int timer_poll(void)
{
    int timer = due_timer();

    if (timer >= 0) {
        state.timers[timer].rang = 1;
        ui_log("timer zero %d", timer);
    }
    return timer;
}

void timers_forget_missed(void)
{
    for (int i = 0; i < MAX_TIMERS; i++)
        if (timer_is_running(i) && timer_left(i) <= 0)
            state.timers[i].rang = 1;
}
