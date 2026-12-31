/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The rules of Klondike solitaire: the piles, what may move where, undo. */
#ifndef SOLITAIRE_RULES_H
#define SOLITAIRE_RULES_H

#include "card.h"

#define COLUMNS      7
#define PILE_MAX     24         /* the stock after the deal; a column has at
                                 * most 6 hidden cards and 13 open ones */

enum pile_id {
    STOCK, WASTE,
    FOUNDATION,                                 /* one for each suit */
    COLUMN = FOUNDATION + SUITS,
    PILES = COLUMN + COLUMNS,
};

static inline bool is_foundation(int pile)
{
    return pile >= FOUNDATION && pile < COLUMN;
}

static inline bool is_column(int pile)
{
    return pile >= COLUMN && pile < PILES;
}

struct pile {
    uint8_t count;
    uint8_t hidden;             /* columns: the first ones, face down */
    card_t cards[PILE_MAX];     /* the last one is on top */
};

struct move { uint8_t from, to, count; };

/* A move in the log */
struct past_move {
    uint16_t from : 4, to : 4, count : 5;
    uint16_t revealed : 1;      /* it turned a card of `from` over */
    uint16_t automatic : 1;     /* undone together with the one before */
};

#define LOG_MAX 1500            /* then the oldest can't be undone any more */

struct solitaire {
    uint32_t deal;              /* the deal's number */
    uint8_t draw_count;         /* 1 or 3 */
    struct pile piles[PILES];
    uint16_t moves;             /* the player's, less those undone */
    uint16_t log_count;
    struct past_move log[LOG_MAX];
};

void solitaire_deal(struct solitaire *game, uint32_t deal, int draw_count);

/* The card on top, or -1 */
int pile_top(const struct pile *pile);

bool solitaire_can_move(const struct solitaire *game, struct move move);
/* Make a move of the player's; false if the rules don't allow it */
bool solitaire_move(struct solitaire *game, struct move move);
/* The move that a press of the stock makes: draw, or turn the waste over.
 * Its count is 0 when both are empty. */
struct move solitaire_draw_move(const struct solitaire *game);
bool solitaire_draw(struct solitaire *game);

/* Move one card to its foundation that no longer has a use elsewhere, as part
 * of the player's last move. false: there is none. */
bool solitaire_auto_move(struct solitaire *game);
/* No other card can need this one to lie on */
bool solitaire_is_safe_to_put_up(const struct solitaire *game, card_t card);

/* Take back the last move with its automatic ones */
bool solitaire_undo(struct solitaire *game);

bool solitaire_is_won(const struct solitaire *game);
/* Nothing is hidden any more, so putting the cards up is all that is left */
bool solitaire_is_solved(const struct solitaire *game);

/* Is every card there once, and every pile as the rules leave it? For what
 * comes from a file, and for the tests. */
bool solitaire_is_valid(const struct solitaire *game);

#endif
