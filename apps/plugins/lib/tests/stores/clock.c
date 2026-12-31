/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "store.h"
#include "../../../clockapp/alarms.h"
#include "../../../clockapp/calendar.h"
#include "../../../clockapp/state.h"
#include "../../../clockapp/timers.h"

const char *const store_name = "Clock";
const bool store_is_settings = false;

/* of its other files: nothing runs, and there is no time */
bool alarm_is_armed(void) { return false; }
bool timers_are_running(void) { return false; }
void timers_forget_missed(void) {}
int32_t seconds_now(void) { return 0; }
bool time_is_set(void) { return true; }
void running_time_resume(struct running_time *time, int32_t tick,
                         int32_t since)
{
    (void)time, (void)tick, (void)since;
}

void store_load(void)
{
    state_load();
}

int store_number(void) { return state.alarms[7].hour; }

void store_set(int number)
{
    state.alarms[7].used = 1;
    state.alarms[7].hour = number;
}

bool store_save(void)
{
    state_save();
    return false;
}
