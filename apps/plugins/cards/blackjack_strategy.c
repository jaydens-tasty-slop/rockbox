/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Basic strategy, as the tables players learn: a row for the hand, a column
 * for the dealer's card from 2 to 10 and the ace. */
#include "blackjack_strategy.h"

/*  H hit   S stand   P split
 *  D double, or hit where that isn't allowed
 *  d double, or stand where that isn't allowed */

static const char hard_hands[][11] = {
    /* 2345678910A */
    "HHHHHHHHHH",               /* 8 and less */
    "HDDDDHHHHH",               /* 9 */
    "DDDDDDDDHH",               /* 10 */
    "DDDDDDDDDH",               /* 11 */
    "HHSSSHHHHH",               /* 12 */
    "SSSSSHHHHH",               /* 13 to 16 */
    "SSSSSSSSSS",               /* 17 and more */
};

static const char soft_hands[][11] = {
    "HHHDDHHHHH",               /* ace and 2 */
    "HHHDDHHHHH",
    "HHDDDHHHHH",               /* ace and 4 */
    "HHDDDHHHHH",
    "HDDDDHHHHH",               /* ace and 6 */
    "SddddSSHHH",
    "SSSSSSSSSS",               /* ace and 8, and more */
};

static const char pairs[][11] = {
    "PPPPPPPPPP",               /* aces */
    "PPPPPPHHHH",               /* 2 */
    "PPPPPPHHHH",
    "HHHPPHHHHH",               /* 4 */
    "DDDDDDDDHH",
    "PPPPPHHHHH",               /* 6 */
    "PPPPPPHHHH",
    "PPPPPPPPPP",               /* 8 */
    "PPPPPSPPSS",
    "SSSSSSSSSS",               /* 10 */
};

/* The same without doubling after a split, for the pairs it changes */
static const char pairs_no_double[][11] = {
    "PPPPPPPPPP",
    "HHPPPPHHHH",
    "HHPPPPHHHH",
    "HHHHHHHHHH",
    "DDDDDDDDHH",
    "HPPPPHHHHH",
    "PPPPPPHHHH",
    "PPPPPPPPPP",
    "PPPPPSPPSS",
    "SSSSSSSSSS",
};

static char hard_hand_play(int total, int column)
{
    if (total <= 8)
        return hard_hands[0][column];
    if (total <= 12)
        return hard_hands[total - 8][column];
    return hard_hands[total <= 16 ? 5 : 6][column];
}

/* Where a dealer who draws to a soft 17 makes a difference */
static char soft_17_play(int total, bool soft, int dealer)
{
    if (!soft && total == 11 && dealer == 1)
        return 'D';
    if (soft && total == 18 && dealer == 2)
        return 'd';
    if (soft && total == 19 && dealer == 6)
        return 'd';
    return 0;
}

static char table_play(const struct blackjack *game)
{
    const struct bj_hand *hand = &game->hands[game->active];
    int dealer = bj_card_value(game->dealer.cards[0]);
    int column = dealer == 1 ? 9 : dealer - 2;
    bool soft;
    int total = bj_total(hand, &soft);
    char special = 0;

    if (bj_can(game, BJ_SPLIT)) {
        int pair = bj_card_value(hand->cards[0]) - 1;
        return game->rules.double_after_split ? pairs[pair][column]
                                              : pairs_no_double[pair][column];
    }
    if (game->rules.dealer_hits_soft_17)
        special = soft_17_play(total, soft, dealer);
    if (special)
        return special;
    /* two aces that can't be split are a soft 12 */
    if (soft && total == 12)
        return 'H';
    return soft ? soft_hands[total >= 19 ? 6 : total - 13][column]
                : hard_hand_play(total, column);
}

enum bj_action bj_advice(const struct blackjack *game)
{
    switch (table_play(game)) {
    case 'P':
        return BJ_SPLIT;
    case 'D':
        return bj_can(game, BJ_DOUBLE) ? BJ_DOUBLE : BJ_HIT;
    case 'd':
        return bj_can(game, BJ_DOUBLE) ? BJ_DOUBLE : BJ_STAND;
    case 'S':
        return BJ_STAND;
    default:
        return BJ_HIT;
    }
}
