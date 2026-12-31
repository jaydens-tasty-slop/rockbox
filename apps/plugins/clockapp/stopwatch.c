/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "stopwatch.h"
#include "lib/ui/ui.h"

bool stopwatch_is_running(void)
{
    return state.stopwatch.time.running;
}

int32_t stopwatch_value(void)
{
    return running_time_value(&state.stopwatch.time);
}

void stopwatch_start(void)
{
    running_time_start(&state.stopwatch.time);
    ui_log("sw start");
}

void stopwatch_stop(void)
{
    running_time_stop(&state.stopwatch.time);
    ui_log("sw stop");
}

void stopwatch_lap(void)
{
    state.stopwatch.lap_ends[state.stopwatch.laps % MAX_LAPS] =
        stopwatch_value();
    state.stopwatch.laps++;
    ui_log("sw lap %d", (int)state.stopwatch.laps);
}

void stopwatch_reset(void)
{
    if (stopwatch_is_running())
        return;
    running_time_reset(&state.stopwatch.time);
    state.stopwatch.laps = 0;
    ui_log("sw reset");
}

int stopwatch_laps_kept(void)
{
    /* once some are lost, the oldest left only says when the next began */
    return state.stopwatch.laps <= MAX_LAPS ? (int)state.stopwatch.laps
                                            : MAX_LAPS - 1;
}

int32_t stopwatch_lap_end(int lap)
{
    return lap > 0 ? state.stopwatch.lap_ends[(lap - 1) % MAX_LAPS] : 0;
}

int32_t stopwatch_lap_time(int lap)
{
    return stopwatch_lap_end(lap) - stopwatch_lap_end(lap - 1);
}

void stopwatch_lap_extremes(int32_t *shortest, int32_t *longest)
{
    int last = state.stopwatch.laps;

    *shortest = INT_MAX;
    *longest = 0;
    for (int lap = last - stopwatch_laps_kept() + 1; lap <= last; lap++) {
        *shortest = MIN(*shortest, stopwatch_lap_time(lap));
        *longest = MAX(*longest, stopwatch_lap_time(lap));
    }
}
