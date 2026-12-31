/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Plays blackjack on the PC: random legal rounds, in which no card may appear
 * more often than the shoe holds it and no chip may get lost, and many rounds
 * by the strategy's advice, whose result shows whether the rules and the
 * tables are right (the house keeps about half a percent). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../blackjack_strategy.h"

#define RANDOM_ROUNDS   2000000
#define ADVISED_ROUNDS  20000000

static struct blackjack game;

#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            printf("line %d: %s\n", __LINE__, #condition); \
            exit(1); \
        } \
    } while (0)

/* ---- cards and chips ---- */

static void count_hand(const struct bj_hand *hand, int *seen)
{
    for (int i = 0; i < hand->count; i++)
        seen[hand->cards[i]]++;
}

/* The cards on the table are cards of the shoe that were dealt from it */
static void check_cards(void)
{
    int on_table[DECK_SIZE] = { 0 }, dealt[DECK_SIZE] = { 0 };

    count_hand(&game.dealer, on_table);
    for (int i = 0; i < game.hand_count; i++)
        count_hand(&game.hands[i], on_table);
    for (int i = 0; i < game.dealt; i++)
        dealt[game.shoe[i]]++;
    for (int card = 0; card < DECK_SIZE; card++)
        CHECK(on_table[card] <= dealt[card]);
    CHECK(bj_is_valid(&game));
}

static int chips_on_table(void)
{
    int chips = game.insurance;

    for (int i = 0; i < game.hand_count; i++)
        chips += game.hands[i].bet;
    return chips;
}

static void play_random_round(int bet)
{
    int before = game.chips;

    CHECK(bj_deal(&game, bet));
    while (game.phase != BJ_BETTING) {
        CHECK(game.chips + chips_on_table() == before);
        check_cards();
        if (game.phase == BJ_INSURANCE) {
            CHECK(!bj_act(&game, BJ_HIT));
            bj_insure(&game, rand() % 2);
        } else {
            enum bj_action action = rand() % BJ_ACTIONS;
            bool allowed = bj_can(&game, action);
            CHECK(bj_act(&game, action) == allowed);
        }
    }
    check_cards();
    CHECK(game.chips == before + game.won);
    CHECK(game.chips >= 0);
}

static void play_random(void)
{
    static const uint8_t decks[] = { 1, 2, 4, 6, 8 };
    int refills = 0;

    for (int i = 0; i < RANDOM_ROUNDS; i++) {
        if (i % 1000 == 0) {
            struct bj_rules rules = {
                .decks = decks[rand() % 5], .dealer_hits_soft_17 = rand() % 2,
                .double_after_split = rand() % 2,
            };
            bj_set_rules(&game, &rules);
        }
        if (game.chips < BET_MIN) {
            bj_refill(&game);
            refills++;
        }
        int most = game.chips / BET_MIN;
        play_random_round((1 + rand() % (most < 20 ? most : 20)) * BET_MIN);
    }
    printf("%d random rounds, %d refills\n", RANDOM_ROUNDS, refills);
}

/* ---- the strategy ---- */

static void play_advised(const struct bj_rules *rules, const char *name)
{
    long long won = 0;

    bj_start(&game, rules, 7);
    for (int i = 0; i < ADVISED_ROUNDS; i++) {
        game.chips = 1000000;
        CHECK(bj_deal(&game, 100));
        if (game.phase == BJ_INSURANCE)
            bj_insure(&game, false);
        while (game.phase == BJ_PLAYING)
            CHECK(bj_act(&game, bj_advice(&game)));
        won += game.won;
    }
    printf("%s: the player gets %+.3f%% of the bets\n", name,
           (double)won / ADVISED_ROUNDS);
}

int main(void)
{
    static const struct bj_rules rules[] = {
        { 6, false, true }, { 6, true, true }, { 6, false, false },
    };
    static const char *const names[] = {
        "6 decks, stands on soft 17", "6 decks, hits soft 17",
        "6 decks, no double after split",
    };

    srand(1);
    bj_start(&game, &rules[0], 1);
    play_random();
    for (int i = 0; i < 3; i++)
        play_advised(&rules[i], names[i]);
    return 0;
}
