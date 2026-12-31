/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <string.h>
#include "solitaire_rules.h"

#define LOG_DROP (LOG_MAX / 3)  /* how much goes when the log is full */

int pile_top(const struct pile *pile)
{
    return pile->count ? pile->cards[pile->count - 1] : -1;
}

static void push(struct pile *pile, card_t card)
{
    pile->cards[pile->count++] = card;
}

/* ---- the deal ---- */

void solitaire_deal(struct solitaire *game, uint32_t deal, int draw_count)
{
    card_t deck[DECK_SIZE];
    uint32_t random = deal;
    int next = 0;

    memset(game, 0, sizeof(*game));
    game->deal = deal;
    game->draw_count = draw_count;

    cards_fill(deck, 1);
    cards_shuffle(deck, DECK_SIZE, &random);
    for (int column = 0; column < COLUMNS; column++) {
        struct pile *pile = &game->piles[COLUMN + column];

        for (int i = 0; i <= column; i++)
            push(pile, deck[next++]);
        pile->hidden = column;
    }
    while (next < DECK_SIZE)
        push(&game->piles[STOCK], deck[next++]);
}

/* ---- what may move ---- */

static bool fits_on_foundation(const struct pile *foundation, card_t card,
                               int suit)
{
    return card_suit(card) == suit && card_rank(card) == foundation->count;
}

static bool fits_on_column(const struct pile *column, card_t card)
{
    int top = pile_top(column);

    if (top < 0)
        return card_rank(card) == KING;
    return card_rank(card) == card_rank(top) - 1 &&
           card_is_red(card) != card_is_red(top);
}

bool solitaire_can_move(const struct solitaire *game, struct move move)
{
    if (move.from >= PILES || move.to >= PILES || move.from == move.to)
        return false;

    const struct pile *from = &game->piles[move.from];
    const struct pile *to = &game->piles[move.to];

    if (move.count == 0 || move.count > from->count - from->hidden)
        return false;
    if (move.from == STOCK || move.to == STOCK || move.to == WASTE) {
        struct move draw = solitaire_draw_move(game);
        return move.from == draw.from && move.to == draw.to &&
               move.count == draw.count;
    }
    if (move.count > 1 && !(is_column(move.from) && is_column(move.to)))
        return false;

    card_t card = from->cards[from->count - move.count];
    if (is_foundation(move.to))
        return fits_on_foundation(to, card, move.to - FOUNDATION);
    return fits_on_column(to, card);
}

struct move solitaire_draw_move(const struct solitaire *game)
{
    int stock = game->piles[STOCK].count;

    if (stock == 0)
        return (struct move){ WASTE, STOCK, game->piles[WASTE].count };
    return (struct move){ STOCK, WASTE, stock < game->draw_count
                                        ? stock : game->draw_count };
}

/* ---- moving ---- */

/* Cards are drawn one after the other, so between the stock and the waste
 * their order turns round; elsewhere they move as one */
static void transfer(struct solitaire *game, int from_id, int to_id, int count)
{
    struct pile *from = &game->piles[from_id], *to = &game->piles[to_id];
    bool turns_round = from_id == STOCK || to_id == STOCK;
    const card_t *cards = &from->cards[from->count - count];

    for (int i = 0; i < count; i++)
        push(to, cards[turns_round ? count - 1 - i : i]);
    from->count -= count;
}

static void log_move(struct solitaire *game, struct past_move past)
{
    if (game->log_count == LOG_MAX) {
        game->log_count -= LOG_DROP;
        memmove(game->log, game->log + LOG_DROP,
                game->log_count * sizeof(game->log[0]));
    }
    game->log[game->log_count++] = past;
}

static void make_move(struct solitaire *game, struct move move, bool automatic)
{
    struct pile *from = &game->piles[move.from];

    transfer(game, move.from, move.to, move.count);
    bool reveals = from->hidden > 0 && from->hidden == from->count;
    if (reveals)
        from->hidden--;
    log_move(game, (struct past_move){
        .from = move.from, .to = move.to, .count = move.count,
        .revealed = reveals, .automatic = automatic,
    });
}

bool solitaire_move(struct solitaire *game, struct move move)
{
    if (!solitaire_can_move(game, move))
        return false;
    make_move(game, move, false);
    game->moves++;
    return true;
}

bool solitaire_draw(struct solitaire *game)
{
    return solitaire_move(game, solitaire_draw_move(game));
}

/* ---- automatic moves ---- */

/* The cards that could lie on this one are the two of the other colour one
 * lower; once those are up, or can go up at any time, nothing needs it */
bool solitaire_is_safe_to_put_up(const struct solitaire *game, card_t card)
{
    const struct pile *foundations = &game->piles[FOUNDATION];
    int other_colour = card_is_red(card) ? SPADES : HEARTS;
    int rank = card_rank(card);

    return rank <= 1 || (foundations[other_colour].count >= rank &&
                         foundations[other_colour + 2].count >= rank);
}

bool solitaire_auto_move(struct solitaire *game)
{
    bool solved = solitaire_is_solved(game);

    for (int from = WASTE; from < PILES; from++) {
        int card = pile_top(&game->piles[from]);

        /* With three at a time, taking a card from the waste changes which
         * cards come up next: that is for the player to decide */
        if (card < 0 || is_foundation(from) ||
            (from == WASTE && game->draw_count > 1))
            continue;

        struct move move = { from, FOUNDATION + card_suit(card), 1 };
        if (solitaire_can_move(game, move) &&
            (solved || solitaire_is_safe_to_put_up(game, card))) {
            make_move(game, move, true);
            return true;
        }
    }
    /* what is left of a solved game may still be in the stock */
    if (solved && !solitaire_is_won(game)) {
        make_move(game, solitaire_draw_move(game), true);
        return true;
    }
    return false;
}

/* ---- undo ---- */

static void take_back(struct solitaire *game, struct past_move past)
{
    if (past.revealed)
        game->piles[past.from].hidden++;
    transfer(game, past.to, past.from, past.count);
}

bool solitaire_undo(struct solitaire *game)
{
    struct past_move past;

    if (game->log_count == 0)
        return false;
    do {
        past = game->log[--game->log_count];
        take_back(game, past);
    } while (past.automatic && game->log_count > 0);
    if (game->moves > 0)
        game->moves--;
    return true;
}

/* ---- the end ---- */

bool solitaire_is_won(const struct solitaire *game)
{
    int up = 0;

    for (int suit = 0; suit < SUITS; suit++)
        up += game->piles[FOUNDATION + suit].count;
    return up == DECK_SIZE;
}

bool solitaire_is_solved(const struct solitaire *game)
{
    for (int pile = COLUMN; pile < PILES; pile++)
        if (game->piles[pile].hidden)
            return false;
    /* One at a time, every card of the stock comes up. Three at a time, some
     * may never. */
    return game->draw_count == 1 ||
           game->piles[STOCK].count + game->piles[WASTE].count == 0;
}

/* ---- checking ---- */

static bool foundation_is_valid(const struct pile *pile, int suit)
{
    for (int i = 0; i < pile->count; i++)
        if (pile->cards[i] != card_make(suit, i))
            return false;
    return true;
}

static bool column_is_valid(const struct pile *pile)
{
    if (pile->hidden > 0 && pile->hidden >= pile->count)
        return false;
    for (int i = pile->hidden + 1; i < pile->count; i++) {
        card_t below = pile->cards[i - 1], card = pile->cards[i];
        if (card_rank(card) != card_rank(below) - 1 ||
            card_is_red(card) == card_is_red(below))
            return false;
    }
    return true;
}

static bool log_is_valid(const struct solitaire *game)
{
    if (game->log_count > LOG_MAX)
        return false;
    for (int i = 0; i < game->log_count; i++) {
        struct past_move past = game->log[i];
        if (past.from >= PILES || past.to >= PILES || past.from == past.to ||
            past.count == 0)
            return false;
    }
    return true;
}

bool solitaire_is_valid(const struct solitaire *game)
{
    uint8_t seen[DECK_SIZE] = { 0 };
    int total = 0;

    if (game->draw_count != 1 && game->draw_count != 3)
        return false;
    for (int id = 0; id < PILES; id++) {
        const struct pile *pile = &game->piles[id];

        if (pile->count > PILE_MAX || (pile->hidden && !is_column(id)))
            return false;
        for (int i = 0; i < pile->count; i++) {
            if (pile->cards[i] >= DECK_SIZE || seen[pile->cards[i]]++)
                return false;
            total++;
        }
        if (is_foundation(id) && !foundation_is_valid(pile, id - FOUNDATION))
            return false;
        if (is_column(id) && !column_is_valid(pile))
            return false;
    }
    return total == DECK_SIZE && log_is_valid(game);
}
