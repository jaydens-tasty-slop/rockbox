/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Finds deals of solitaire that can be won, on the PC:
 *
 *     find_winnable FIRST LAST > list
 *
 * prints the number of each deal it could win drawing three cards at a time.
 * Every card that comes up drawing three also comes up drawing one, so those
 * deals can be won either way. It searches in depth, trying the most
 * promising move first and never the same position twice, a few times over
 * with some chance in the order. Each win is played again from the deal by
 * the game's own rules before it counts. A deal it doesn't print may still be
 * winnable. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../solitaire_rules.h"

#define ATTEMPTS        12
#define NODES           30000   /* positions looked at in one attempt */
#define DEPTH_MAX       400
#define CANDIDATES_MAX  200
#define SEEN_SIZE       (1 << 17)

struct candidate { int draws; struct move move; card_t card; int value; };

static struct solitaire game;
static uint64_t seen[SEEN_SIZE];
static struct candidate path[DEPTH_MAX];
static int path_length, nodes, chance;

/* ---- positions seen ---- */

static uint64_t hash_pile(const struct pile *pile)
{
    uint64_t hash = 14695981039346656037u + pile->hidden;

    for (int i = 0; i < pile->count; i++)
        hash = (hash ^ (pile->cards[i] + 1)) * 1099511628211u;
    return hash ^ (hash >> 29);
}

/* Which column a run is in makes no difference, so the columns are added */
static uint64_t hash_game(void)
{
    uint64_t hash = hash_pile(&game.piles[STOCK]) * 3 +
                    hash_pile(&game.piles[WASTE]) * 5;

    for (int suit = 0; suit < SUITS; suit++)
        hash = hash * 31 + game.piles[FOUNDATION + suit].count;
    for (int id = COLUMN; id < PILES; id++)
        hash += hash_pile(&game.piles[id]) * 0x9E3779B97F4A7C15u;
    return hash | 1;
}

static bool seen_before(uint64_t hash)
{
    unsigned slot = (hash >> 20) % SEEN_SIZE;

    while (seen[slot] && seen[slot] != hash)
        slot = (slot + 1) % SEEN_SIZE;
    if (seen[slot])
        return true;
    seen[slot] = hash;
    return false;
}

/* ---- the moves of a position ---- */

static int value_of(struct move move, int draws)
{
    const struct pile *from = &game.piles[move.from];
    int left = from->count - move.count;
    int value = chance ? rand() % chance : 0;

    if (move.from == WASTE)
        return value + (is_foundation(move.to) ? 55 : 45) - draws;
    if (is_foundation(move.from))
        return value + 3;
    if (from->hidden && left == from->hidden)
        return value + 70 + from->hidden;
    if (is_foundation(move.to))
        return value + 60;
    return value + (left == 0 ? 30 : 10);
}

/* A king alone at the foot of a column gains nothing in another */
static bool is_pointless(struct move move)
{
    const struct pile *from = &game.piles[move.from];

    return is_column(move.from) && is_column(move.to) &&
           move.count == from->count && card_rank(from->cards[0]) == KING;
}

static int add_moves(struct candidate *list, int count, int from, int draws)
{
    const struct pile *pile = &game.piles[from];
    int longest = is_column(from) ? pile->count - pile->hidden : 1;

    for (int run = 1; run <= longest; run++)
        for (int to = FOUNDATION; to < PILES; to++) {
            struct move move = { from, to, run };
            if (count < CANDIDATES_MAX && !is_pointless(move) &&
                solitaire_can_move(&game, move))
                list[count++] = (struct candidate){
                    draws, move, pile_top(pile), value_of(move, draws) };
        }
    return count;
}

/* The moves with the cards on the board, and with each card that comes up
 * going once through the stock */
static int find_candidates(struct candidate *list)
{
    int cards = game.piles[STOCK].count + game.piles[WASTE].count;
    int rounds = cards / game.draw_count + 3;
    struct pile stock = game.piles[STOCK], waste = game.piles[WASTE];
    int count = 0;

    for (int from = FOUNDATION; from < PILES; from++)
        count = add_moves(list, count, from, 0);
    for (int draws = 0; draws < rounds && cards > 0; draws++) {
        count = add_moves(list, count, WASTE, draws);
        solitaire_draw(&game);
    }
    game.piles[STOCK] = stock;
    game.piles[WASTE] = waste;
    game.log_count = 0;
    return count;
}

static int best_first(const void *a, const void *b)
{
    return ((const struct candidate *)b)->value -
           ((const struct candidate *)a)->value;
}

/* ---- the search ---- */

static void play(struct candidate candidate)
{
    for (int i = 0; i < candidate.draws; i++)
        solitaire_draw(&game);
    if (!solitaire_move(&game, candidate.move)) {
        fprintf(stderr, "deal %u: an illegal move\n", (unsigned)game.deal);
        exit(1);
    }
    while (solitaire_auto_move(&game))
        ;
    game.log_count = 0;         /* nothing here undoes */
}

static bool solve(int depth)
{
    struct candidate list[CANDIDATES_MAX];
    struct pile before[PILES];

    if (solitaire_is_won(&game)) {
        path_length = depth;
        return true;
    }
    if (depth == DEPTH_MAX || ++nodes > NODES || seen_before(hash_game()))
        return false;

    int count = find_candidates(list);
    qsort(list, count, sizeof(list[0]), best_first);
    memcpy(before, game.piles, sizeof(before));
    for (int i = 0; i < count && nodes <= NODES; i++) {
        path[depth] = list[i];
        play(list[i]);
        if (solve(depth + 1))
            return true;
        memcpy(game.piles, before, sizeof(before));
    }
    return false;
}

static bool replay_wins(unsigned deal)
{
    solitaire_deal(&game, deal, 3);
    for (int i = 0; i < path_length; i++)
        play(path[i]);
    return solitaire_is_won(&game) && solitaire_is_valid(&game);
}

/* The same cards moved, drawing one at a time until each comes up */
static bool replay_wins_drawing_one(unsigned deal)
{
    solitaire_deal(&game, deal, 3);
    for (int i = 0; i < path_length; i++) {
        struct candidate step = path[i];

        game.draw_count = 1;
        for (step.draws = 0; step.move.from == WASTE &&
             pile_top(&game.piles[WASTE]) != step.card; )
            solitaire_draw(&game);
        /* the automatic moves of the search left the waste alone */
        game.draw_count = 3;
        play(step);
    }
    return solitaire_is_won(&game) && solitaire_is_valid(&game);
}

static bool find_win(unsigned deal)
{
    for (int attempt = 0; attempt < ATTEMPTS; attempt++) {
        chance = attempt * 5;
        nodes = 0;
        memset(seen, 0, sizeof(seen));
        solitaire_deal(&game, deal, 3);
        if (solve(0))
            return replay_wins(deal) && replay_wins_drawing_one(deal);
    }
    return false;
}

int main(int argc, char **argv)
{
    if (argc != 3)
        return 1;
    srand(1);
    for (unsigned deal = atoi(argv[1]); deal <= (unsigned)atoi(argv[2]); deal++)
        if (find_win(deal)) {
            printf("%u\n", deal);
            fflush(stdout);
        }
    return 0;
}
