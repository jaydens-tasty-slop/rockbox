/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Up to MAX_TIMERS timers at once. A timer is known by its index in
 * state.timers. Durations are in centiseconds. */
#ifndef CLOCK_TIMERS_H
#define CLOCK_TIMERS_H

#include "state.h"

int timer_count(void);
bool timer_is_used(int index);
bool timer_is_running(int index);
/* "Running", "Paused" or "Time's up", with this much left */
const char *timer_status(int index, int32_t left);
bool timers_are_running(void);

/* Start a new one: its index, or -1 if there are MAX_TIMERS */
int timer_add(int32_t duration);
void timer_pause(int index);
void timer_resume(int index);
void timer_restart(int index);
void timer_extend(int index, int32_t duration);
void timer_cancel(int index);
void timer_cancel_all(void);

/* Negative: overtime */
int32_t timer_left(int index);
/* How much of the duration `left` is */
int timer_permille(int index, int32_t left);

/* The one to show where there is room for one, or -1 */
int timer_soonest(void);
/* One that has just run out, or -1. Call it several times a second. */
int timer_poll(void);
bool timer_is_due(void);
/* Those that ran out while Clock was closed don't ring now */
void timers_forget_missed(void);

#endif
