/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SOLITAIRE_DEALS_H
#define SOLITAIRE_DEALS_H

#include "card.h"

/* true: a win is known, drawing one or three cards. false: nobody looked, or
 * none was found. */
bool solitaire_deal_is_winnable(uint32_t deal);
/* The number of a new deal */
uint32_t solitaire_pick_deal(uint32_t *random, bool winnable_only);

#endif
