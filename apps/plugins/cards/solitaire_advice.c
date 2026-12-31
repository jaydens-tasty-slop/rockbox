/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "solitaire_advice.h"

/* How much a move helps. From USEFUL on it is progress that can't go round
 * in circles, so it can be a hint. */
enum {
    WORTH_NOTHING = 0,          /* a king from one empty column to another */
    WORTH_TAKING_DOWN = 2,      /* from a foundation */
    WORTH_SPLITTING = 5,        /* a part of a run, for nothing */
    WORTH_AN_EMPTY_COLUMN = 8,  /* with no king to put there */
    USEFUL = 20,
    WORTH_UNCOVERING = 40,      /* a card that can go up then */
    WORTH_ROOM_FOR_KING = 43,
    WORTH_USING_WASTE = 45,
    WORTH_REVEALING = 50,       /* and one more for each hidden card */
    WORTH_PUTTING_UP = 70,
    WORTH_PUTTING_UP_SAFELY = 90,
};

static bool can_put_up(const struct solitaire *game, card_t card)
{
    const struct pile *foundation =
        &game->piles[FOUNDATION + card_suit(card)];

    return card_rank(card) == foundation->count;
}

/* Is there a king that an empty column would help? */
static bool king_waits(const struct solitaire *game)
{
    int waste = pile_top(&game->piles[WASTE]);

    if (waste >= 0 && card_rank(waste) == KING)
        return true;
    for (int id = COLUMN; id < PILES; id++) {
        const struct pile *pile = &game->piles[id];
        if (pile->hidden && card_rank(pile->cards[pile->hidden]) == KING)
            return true;
    }
    return false;
}

static int worth_between_columns(const struct solitaire *game,
                                 struct move move)
{
    const struct pile *from = &game->piles[move.from];
    int left = from->count - move.count;

    if (left == 0) {
        if (card_rank(from->cards[0]) == KING)
            return WORTH_NOTHING;
        return king_waits(game) ? WORTH_ROOM_FOR_KING : WORTH_AN_EMPTY_COLUMN;
    }
    if (left == from->hidden)
        return WORTH_REVEALING + from->hidden;
    return can_put_up(game, from->cards[left - 1]) ? WORTH_UNCOVERING
                                                   : WORTH_SPLITTING;
}

static int worth(const struct solitaire *game, struct move move)
{
    if (is_foundation(move.to))
        return solitaire_is_safe_to_put_up(game,
                                           pile_top(&game->piles[move.from]))
            ? WORTH_PUTTING_UP_SAFELY : WORTH_PUTTING_UP;
    if (move.from == WASTE)
        return WORTH_USING_WASTE;
    if (is_foundation(move.from))
        return WORTH_TAKING_DOWN;
    return worth_between_columns(game, move);
}

/* ---- the moves of a pile ---- */

struct ranking {
    struct move *options;
    int worths[OPTIONS_MAX];
    int count;
};

static void rank_option(struct ranking *ranking, struct move move, int value)
{
    int place = ranking->count;

    if (place == OPTIONS_MAX)
        return;
    while (place > 0 && ranking->worths[place - 1] < value) {
        ranking->options[place] = ranking->options[place - 1];
        ranking->worths[place] = ranking->worths[place - 1];
        place--;
    }
    ranking->options[place] = move;
    ranking->worths[place] = value;
    ranking->count++;
}

/* Where a run of a certain length can go. One empty column is as good as
 * another. */
static void rank_run(struct ranking *ranking, const struct solitaire *game,
                     int from, int run)
{
    bool empty_seen = false;

    for (int to = FOUNDATION; to < PILES; to++) {
        struct move move = { from, to, run };
        bool empty = is_column(to) && game->piles[to].count == 0;

        if ((empty && empty_seen) || !solitaire_can_move(game, move))
            continue;
        empty_seen |= empty;
        rank_option(ranking, move, worth(game, move));
    }
}

static void rank_pile(struct ranking *ranking, const struct solitaire *game,
                      int from, int run)
{
    const struct pile *pile = &game->piles[from];
    int longest = is_column(from) ? pile->count - pile->hidden : 1;

    if (run > 0) {
        rank_run(ranking, game, from, run);
        return;
    }
    for (run = longest; run > 0; run--)
        rank_run(ranking, game, from, run);
}

int solitaire_options(const struct solitaire *game, int from, int run,
                      struct move options[OPTIONS_MAX])
{
    struct ranking ranking = { .options = options };

    if (from != STOCK)
        rank_pile(&ranking, game, from, run);
    return ranking.count;
}

/* ---- hints ---- */

static bool can_use(const struct solitaire *game, card_t card)
{
    if (can_put_up(game, card))
        return true;
    for (int id = COLUMN; id < PILES; id++) {
        int top = pile_top(&game->piles[id]);
        if (top < 0 ? card_rank(card) == KING
                    : card_rank(top) == card_rank(card) + 1 &&
                      card_is_red(top) != card_is_red(card))
            return true;
    }
    return false;
}

/* The stock and the waste as one row in the order the cards come up */
static card_t drawn_card(const struct solitaire *game, int index)
{
    const struct pile *stock = &game->piles[STOCK];
    const struct pile *waste = &game->piles[WASTE];

    return index < waste->count
        ? waste->cards[index]
        : stock->cards[stock->count - 1 - (index - waste->count)];
}

/* Does drawing on, starting with `drawn` cards on the waste, bring up a card
 * that can be used? */
static bool drawing_helps(const struct solitaire *game, int drawn)
{
    int total = game->piles[STOCK].count + game->piles[WASTE].count;

    while (drawn < total) {
        drawn += game->draw_count;
        if (drawn > total)
            drawn = total;
        if (can_use(game, drawn_card(game, drawn - 1)))
            return true;
    }
    return false;
}

enum hint solitaire_hint(const struct solitaire *game, struct move *move)
{
    struct move best[OPTIONS_MAX];
    struct ranking ranking = { .options = best };

    for (int from = WASTE; from < PILES; from++)
        rank_pile(&ranking, game, from, 0);
    if (ranking.count > 0 && ranking.worths[0] >= USEFUL) {
        *move = best[0];
        return HINT_MOVE;
    }
    /* this time through the stock, or after turning the waste over */
    if (drawing_helps(game, game->piles[WASTE].count) ||
        drawing_helps(game, 0))
        return HINT_DRAW;
    return HINT_NONE;
}
