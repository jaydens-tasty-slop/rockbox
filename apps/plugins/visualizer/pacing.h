/* SPDX-License-Identifier: GPL-2.0-or-later */
/* How often to draw: as often as the player can. While frames come in time,
 * the CPU rests between them, so the music and everything else have had all
 * they need. How long a frame takes says less, as much of that is waiting for
 * the LCD and decoding music meanwhile. */
#ifndef VISUALIZER_PACING_H
#define VISUALIZER_PACING_H

#include "plugin.h"

/* A new picture: what the last one could do says nothing about it */
void pacing_restart(void);
/* A frame starts, `elapsed` ticks after the last */
void pacing_frame(int elapsed);
/* The rest of a second doesn't count: something else ran */
void pacing_interrupted(void);
/* Frames a second */
int pacing_rate(void);

#endif
