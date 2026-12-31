/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Where the piles of solitaire are on the screen. */
#ifndef SOLITAIRE_BOARD_H
#define SOLITAIRE_BOARD_H

#include "card_table.h"
#include "solitaire_rules.h"

/* Fit the board to an area as wide as the screen */
void board_init(struct rect area);

/* What can be tapped of a pile: for a column all the way down */
struct rect board_pile_area(int pile);
/* The pile at a point, or -1 */
int board_pile_at(int x, int y);
/* How many cards a finger takes there: from the card at y to the last one;
 * 0 when it is on a hidden card or on none */
int board_run_at(const struct solitaire *game, int pile, int y);
/* The last `run` cards of a pile; the empty place without any */
struct rect board_run_area(const struct solitaire *game, int pile, int run);

/* The empty places, under the cards */
void board_draw_places(const struct solitaire *game);

/* Tell the table where every card is. `delays`, unless it is NULL, has the
 * ticks that each card waits before it sets off. */
void board_lay_out(const struct solitaire *game, const uint8_t *delays);
/* The same for a new deal: the cards come out of the stock one by one */
void board_deal_out(const struct solitaire *game);

#endif
