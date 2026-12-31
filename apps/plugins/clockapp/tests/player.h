/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A player without a screen: its clock, its ticks and its card. */
#ifndef CLOCK_TEST_PLAYER_H
#define CLOCK_TEST_PLAYER_H

#include "plugin.h"

#define MINUTES 60
#define HOURS   (60 * MINUTES)
#define DAYS    (24 * HOURS)

/* A time as text: "Thu 2026-12-24 07:00:00" */
void set_clock(const char *text);
const char *clock_text(void);
/* What a player without a battery for its clock has after it was off */
void forget_the_time(void);

/* Time goes by, for the clock and the ticks */
void pass_ticks(int ticks);
void pass(int seconds);
/* The ticks begin again; the clock went on for so many seconds */
void switch_off_for(int seconds);

extern long player_tick;
extern struct user_settings user_settings;
extern int beeps_played;

#endif
