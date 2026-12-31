/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The stopwatch and its laps. Laps count from 1. Times are in
 * centiseconds. */
#ifndef CLOCK_STOPWATCH_H
#define CLOCK_STOPWATCH_H

#include "state.h"

bool stopwatch_is_running(void);
int32_t stopwatch_value(void);

void stopwatch_start(void);
void stopwatch_stop(void);
void stopwatch_lap(void);
/* Only does something when it is stopped */
void stopwatch_reset(void);

/* How many of the last laps are known */
int stopwatch_laps_kept(void);
/* The stopwatch's time when the lap ended; 0 for lap 0 */
int32_t stopwatch_lap_end(int lap);
int32_t stopwatch_lap_time(int lap);
/* The shortest and the longest lap kept */
void stopwatch_lap_extremes(int32_t *shortest, int32_t *longest);

#endif
