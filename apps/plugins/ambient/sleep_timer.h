/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The sleep timer: the light gets dimmer over the last minutes, and then the
 * screen or the player goes off. */
#ifndef AMBIENT_SLEEP_TIMER_H
#define AMBIENT_SLEEP_TIMER_H

#include "plugin.h"

void sleep_timer_start(int minutes);    /* 0: stop it */
/* All its time again, and full light */
void sleep_timer_restart(void);
bool sleep_timer_is_on(void);
bool sleep_timer_is_over(void);
int sleep_timer_minutes_left(void);     /* the one that runs counts whole */
/* How much of the light is left, in percent */
int sleep_timer_light(void);
static inline bool sleep_timer_dims(void) { return sleep_timer_light() < 100; }

#endif
