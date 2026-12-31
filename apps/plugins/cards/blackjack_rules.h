/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The rules of blackjack: the shoe, the hands, the chips. */
#ifndef BLACKJACK_RULES_H
#define BLACKJACK_RULES_H

#include "card.h"

#define DECKS_MAX       8
#define SHOE_MAX        (DECKS_MAX * DECK_SIZE)
#define HANDS_MAX       4       /* after splitting */
#define HAND_CARDS_MAX  22      /* 21 aces and one more */

#define CHIPS_AT_START  1000
#define BET_MIN         10      /* bets are multiples of it, so that half a
                                 * bet and 3 to 2 are whole chips */

struct bj_rules {
    uint8_t decks;
    uint8_t dealer_hits_soft_17;
    uint8_t double_after_split;
};

enum bj_phase {
    BJ_BETTING,                 /* also after a round, its cards still out */
    BJ_INSURANCE,               /* the dealer shows an ace */
    BJ_PLAYING,
};

enum bj_action { BJ_HIT, BJ_STAND, BJ_DOUBLE, BJ_SPLIT, BJ_ACTIONS };

enum bj_result {
    BJ_UNDECIDED, BJ_LOST, BJ_BUST, BJ_PUSH, BJ_WON, BJ_BLACKJACK,
};

struct bj_hand {
    uint8_t count;
    card_t cards[HAND_CARDS_MAX];
    uint8_t from_split;         /* 21 with two cards is no blackjack */
    uint8_t result;
    int32_t bet;
};

struct blackjack {
    struct bj_rules rules;
    uint32_t random;
    card_t shoe[SHOE_MAX];
    uint16_t shoe_size, dealt;
    int32_t chips;              /* without what is bet */
    int32_t insurance;
    int32_t won;                /* by the last round; negative: lost */
    uint8_t phase;
    uint8_t shuffled;           /* before this round */
    uint8_t hand_count, active;
    struct bj_hand hands[HANDS_MAX];
    struct bj_hand dealer;
};

/* A new shoe and the chips to start with */
void bj_start(struct blackjack *game, const struct bj_rules *rules,
              uint32_t seed);
/* Other rules from the next round on, with a new shoe */
void bj_set_rules(struct blackjack *game, const struct bj_rules *rules);
/* The chips to start with, for a player who has run out */
void bj_refill(struct blackjack *game);

/* What a card counts, 1 for an ace */
int bj_card_value(card_t card);
/* The best total; *soft: an ace counts as 11 in it */
int bj_total(const struct bj_hand *hand, bool *soft);
bool bj_is_blackjack(const struct bj_hand *hand);

/* Each does nothing and returns false if it isn't allowed now. When the last
 * hand is played the dealer plays and the round is settled at once. */
bool bj_deal(struct blackjack *game, int bet);
bool bj_insure(struct blackjack *game, bool yes);
bool bj_can(const struct blackjack *game, enum bj_action action);
bool bj_act(struct blackjack *game, enum bj_action action);

/* false: a file on the card was damaged */
bool bj_is_valid(const struct blackjack *game);

#endif
