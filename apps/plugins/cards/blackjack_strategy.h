/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef BLACKJACK_STRATEGY_H
#define BLACKJACK_STRATEGY_H

#include "blackjack_rules.h"

/* What loses the least in the long run, for four decks or more. It never
 * takes insurance. */
enum bj_action bj_advice(const struct blackjack *game);

#endif
