/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Beep patterns that play while everything else goes on. */
#ifndef CLOCK_SOUND_H
#define CLOCK_SOUND_H

#include "plugin.h"

/* The first that is wanted is the one heard; the others wait for it */
enum sound { SOUND_ALARM, SOUND_TIMER, SOUND_GAME, SOUND_COUNT };

#define SOUND_POLL_HZ 20

void sound_start(enum sound sound);
void sound_stop(enum sound sound);
/* It plays, or waits to */
bool sound_is_on(enum sound sound);
bool sound_is_any_on(void);
/* While one is on, call this SOUND_POLL_HZ times a second */
void sound_poll(void);

#endif
