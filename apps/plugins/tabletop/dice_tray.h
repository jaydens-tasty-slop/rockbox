/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The dice on the tray: where they lie, and how they roll to there. What
 * they show is known before they start. */
#ifndef DICE_TRAY_H
#define DICE_TRAY_H

#include "dice_set.h"
#include "lib/ui/ui.h"

/* The place of a die among `count` in area, as large as fits */
struct rect tray_place(struct rect area, int die, int count);

/* Those not held roll in, from now on */
void tray_throw(int count, unsigned held);
/* Nothing moves: another set, say */
void tray_stop(void);
bool tray_is_rolling(void);
/* When the last one comes to rest, in ticks */
long tray_rests_at(void);

/* Die i is the target first_id + i. While they roll it asks for the next
 * frame itself. */
void tray_draw(struct rect area, const struct roll *roll, unsigned held,
               int first_id);

#endif
