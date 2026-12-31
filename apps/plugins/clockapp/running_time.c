/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "running_time.h"

#if HZ != 100
#error "a tick must be a centisecond"
#endif

int32_t running_time_value(const struct running_time *time)
{
    if (!time->running)
        return time->before_start;
    return time->before_start +
           (int32_t)(*rb->current_tick - time->start_tick);
}

void running_time_start(struct running_time *time)
{
    if (time->running)
        return;
    time->running = 1;
    time->start_tick = *rb->current_tick;
}

void running_time_stop(struct running_time *time)
{
    time->before_start = running_time_value(time);
    time->running = 0;
}

void running_time_reset(struct running_time *time)
{
    time->before_start = 0;
    time->running = 0;
}

void running_time_resume(struct running_time *time, int32_t save_tick,
                         int32_t seconds_since)
{
    if (!time->running)
        return;
    time->before_start += save_tick - time->start_tick;
    time->start_tick = *rb->current_tick;
    if (seconds_since >= 0)
        time->before_start += seconds_since * 100;
    else
        time->running = 0;      /* it stopped with the player */
}
