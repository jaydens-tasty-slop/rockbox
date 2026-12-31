/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "card.h"

/* splitmix32: neighbouring seeds, which deal numbers are, give sequences with
 * nothing in common */
uint32_t card_random(uint32_t *random)
{
    uint32_t mixed = *random += 0x9E3779B9;

    mixed = (mixed ^ (mixed >> 16)) * 0x21F0AAAD;
    mixed = (mixed ^ (mixed >> 15)) * 0x735A2D97;
    return mixed ^ (mixed >> 15);
}

void cards_fill(card_t *cards, int decks)
{
    for (int i = 0; i < decks * DECK_SIZE; i++)
        cards[i] = i % DECK_SIZE;
}

void cards_shuffle(card_t *cards, int count, uint32_t *random)
{
    for (int last = count - 1; last > 0; last--) {
        int other = card_random(random) % (last + 1);
        card_t card = cards[last];

        cards[last] = cards[other];
        cards[other] = card;
    }
}
