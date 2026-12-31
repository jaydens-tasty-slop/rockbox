/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The alarms: when the next one rings, and which rings now. An alarm is
 * known by its index in state.alarms. */
#ifndef CLOCK_ALARMS_H
#define CLOCK_ALARMS_H

#include "state.h"

#define WORKDAYS  0x1f
#define WEEKEND   0x60
#define EVERY_DAY 0x7f

/* An alarm is on, and the time is set for it to ring by */
bool alarm_is_armed(void);
/* The alarm that rings next, or -1; `seconds` (or NULL): until then */
int alarm_next(int32_t *seconds);
/* When it rings next: its own time, or the end of a snooze */
void alarm_ring_time(int index, int *hour, int *minute);
/* The day it rings, 0 Sunday, if it rings once */
int alarm_once_weekday(const struct alarm *alarm);

/* An alarm that is due now, or -1. Call it several times a minute. */
int alarm_poll(void);
/* The same where none can ring yet: is one due? */
void alarm_look(void);
bool alarm_is_due(void);
void alarm_snooze(int index);
void alarm_stop(int index);

/* It rang and nobody was there, or it was due and couldn't ring */
void alarm_miss(int index);
void alarm_miss_due(void);
bool alarm_any_missed(void);
void alarm_forget_missed(void);

/* A new alarm for the next five minutes on the clock: its index, or -1 if
 * there are MAX_ALARMS */
int alarm_add(void);
bool alarm_has_room(void);
void alarm_delete(int index);
void alarm_delete_all(void);

#endif
