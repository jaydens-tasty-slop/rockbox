/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The way to finish a leg. Plain C. */
#ifndef SCORE_CHECKOUT_H
#define SCORE_CHECKOUT_H

#include "score_darts.h"

/* The best way to bring `left` to nothing with at most `darts` darts, the
 * way players do it: few darts, large numbers, and doubles that leave
 * another double when they are missed. Returns how many darts it takes; 0:
 * it can't be done. */
int checkout_find(int left, int darts, bool any_checkout,
                  dart route[DARTS_A_VISIT]);

#endif
