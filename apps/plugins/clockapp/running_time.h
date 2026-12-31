/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A time that runs, for the stopwatch, timers and the game clock: also while
 * Clock is closed, and across a restart where the player keeps the time. */
#ifndef CLOCK_RUNNING_TIME_H
#define CLOCK_RUNNING_TIME_H

#include "plugin.h"

struct running_time {
    int32_t before_start;       /* centiseconds from earlier runs */
    int32_t start_tick;
    int32_t unused;             /* (in the file) */
    uint8_t running;
};

int32_t running_time_value(const struct running_time *time);
void running_time_start(struct running_time *time);
void running_time_stop(struct running_time *time);
void running_time_reset(struct running_time *time);
/* Carry on after a restart, in which the ticks began again at 0. It was saved
 * at `save_tick`, and `seconds_since` have passed since, or -1: nobody
 * knows. */
void running_time_resume(struct running_time *time, int32_t save_tick,
                         int32_t seconds_since);

#endif
