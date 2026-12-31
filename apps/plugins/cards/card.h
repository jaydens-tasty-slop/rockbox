/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Playing cards as numbers, and shuffling. No drawing: the rules of the games
 * are built on this and are tested on the PC (tests/). */
#ifndef CARDS_CARD_H
#define CARDS_CARD_H

#include <stdbool.h>
#include <stdint.h>

/* The red suits are the odd ones */
enum suit { SPADES, HEARTS, CLUBS, DIAMONDS, SUITS };
enum rank { ACE, TEN = 9, JACK, QUEEN, KING, RANKS };

#define DECK_SIZE (SUITS * RANKS)

typedef uint8_t card_t;             /* suit * RANKS + rank */

static inline card_t card_make(int suit, int rank)
{
    return suit * RANKS + rank;
}

static inline int card_suit(card_t card)  { return card / RANKS; }
static inline int card_rank(card_t card)  { return card % RANKS; }
static inline bool card_is_red(card_t card) { return card_suit(card) & 1; }

/* `decks` whole decks in order */
void cards_fill(card_t *cards, int decks);
/* The same order for the same *random on every player, for ever: deals are
 * known by their number */
void cards_shuffle(card_t *cards, int count, uint32_t *random);

/* The next number of a sequence; *random is its place in it */
uint32_t card_random(uint32_t *random);

#endif
