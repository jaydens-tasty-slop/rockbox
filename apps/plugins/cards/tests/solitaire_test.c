/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Plays random legal games of solitaire on the PC: no card is ever lost or
 * doubled, and undo goes back through exactly the same states. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../solitaire_advice.h"

#define GAMES 4000
#define MOVES 400

static struct solitaire game;
static struct pile history[MOVES + 1][PILES];
static unsigned moves_made, moves_undone, automatic_moves, wins;

#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            printf("line %d, deal %u, move %d: %s\n", __LINE__, \
                   (unsigned)game.deal, game.moves, #condition); \
            exit(1); \
        } \
    } while (0)

/* Only what is in the piles counts, not what is left behind above the top */
static bool same_piles(const struct pile *a, const struct pile *b)
{
    for (int i = 0; i < PILES; i++)
        if (a[i].count != b[i].count || a[i].hidden != b[i].hidden ||
            memcmp(a[i].cards, b[i].cards, a[i].count))
            return false;
    return true;
}

static void move_automatically(void)
{
    while (solitaire_auto_move(&game)) {
        automatic_moves++;
        CHECK(solitaire_is_valid(&game));
    }
}

/* Any legal move: mostly a pile's own, sometimes the stock */
static bool random_move(void)
{
    struct move options[OPTIONS_MAX];
    int from = rand() % PILES;
    int count = solitaire_options(&game, from, 0, options);

    if (count == 0 || rand() % 4 == 0)
        return solitaire_draw(&game);
    return solitaire_move(&game, options[rand() % count]);
}

/* What isn't allowed must change nothing */
static void try_nonsense(void)
{
    struct pile before[PILES];
    struct move move = { rand() % 16, rand() % 16, rand() % 32 };
    bool allowed = solitaire_can_move(&game, move);

    memcpy(before, game.piles, sizeof(before));
    CHECK(solitaire_move(&game, move) == allowed);
    CHECK(solitaire_is_valid(&game));
    if (allowed)
        CHECK(solitaire_undo(&game));
    CHECK(same_piles(before, game.piles));
}

/* A game with the hints alone; it ends, or a hint went round in circles */
static void play_hints(int deal, int draw_count)
{
    struct move move;
    enum hint hint;

    solitaire_deal(&game, deal, draw_count);
    while ((hint = solitaire_hint(&game, &move)) != HINT_NONE) {
        CHECK(hint == HINT_MOVE ? solitaire_move(&game, move)
                                : solitaire_draw(&game));
        CHECK(game.moves < 1000);
        move_automatically();
        if (solitaire_is_won(&game))
            break;
    }
    wins += solitaire_is_won(&game);
}

static void play_random(int deal, int draw_count)
{
    int made = 0;

    /* a game may get stuck with no legal move at all, so the tries end */
    solitaire_deal(&game, deal, draw_count);
    CHECK(solitaire_is_valid(&game));
    for (int i = 0; i < MOVES && !solitaire_is_won(&game); i++) {
        try_nonsense();
        memcpy(history[made], game.piles, sizeof(game.piles));
        if (!random_move())
            continue;
        CHECK(solitaire_is_valid(&game));
        if (deal % 2)
            move_automatically();
        made++;
        moves_made++;
    }
    CHECK(game.moves == made);
    while (solitaire_undo(&game)) {
        moves_undone++;
        CHECK(made-- > 0);
        CHECK(solitaire_is_valid(&game));
        CHECK(same_piles(history[made], game.piles));
    }
    CHECK(made == 0 && game.moves == 0);
}

int main(void)
{
    srand(1);
    for (int deal = 0; deal < GAMES; deal++)
        play_random(deal, deal % 3 ? 1 : 3);
    printf("%d random games: %u moves, %u automatic, %u undone\n", GAMES,
           moves_made, automatic_moves, moves_undone);
    for (int draw_count = 1; draw_count <= 3; draw_count += 2) {
        wins = 0;
        for (int deal = 0; deal < GAMES; deal++)
            play_hints(deal, draw_count);
        printf("%d games by hints, drawing %d: %u won\n", GAMES, draw_count,
               wins);
    }
    return 0;
}
