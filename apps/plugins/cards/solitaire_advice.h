/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Which moves are worth making: what a press picks up and where it puts it,
 * and hints. */
#ifndef SOLITAIRE_ADVICE_H
#define SOLITAIRE_ADVICE_H

#include "solitaire_rules.h"

#define OPTIONS_MAX 16

/* The moves that the cards of a pile can make, the best first. `run` is how
 * many cards to take, 0 for any. Returns how many there are. */
int solitaire_options(const struct solitaire *game, int from, int run,
                      struct move options[OPTIONS_MAX]);

enum hint { HINT_MOVE, HINT_DRAW, HINT_NONE };
/* The best move there is now, else whether drawing brings up a card that
 * can be used */
enum hint solitaire_hint(const struct solitaire *game, struct move *move);

#endif
