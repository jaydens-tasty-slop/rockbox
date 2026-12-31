/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the files of blackjack share: the state that is saved, and the
 * screens. */
#ifndef BLACKJACK_H
#define BLACKJACK_H

#include "lib/ui/ui.h"
#include "blackjack_rules.h"
#include "card_texts.h"

enum bj_advice_mode {
    ADVICE_OFF,
    ADVICE_SHOWN,               /* the best action's button stands out */
    ADVICE_AFTER_MISTAKES,      /* it says what would have been better */
};

struct blackjack_settings {
    uint8_t decks;              /* an index in blackjack_deck_counts */
    uint8_t dealer_hits_soft_17;
    uint8_t double_after_split;
    uint8_t advice;             /* enum bj_advice_mode */
};

struct blackjack_record {
    uint32_t hands, won, pushed, blackjacks;
    uint32_t most_chips, biggest_win;
    uint32_t decisions, by_strategy;
};

struct blackjack_save {
    struct blackjack_settings settings;
    struct blackjack_record record;
    int32_t bet;
    struct blackjack game;
};

extern struct blackjack_save blackjack;

/* blackjack.c */
#define BLACKJACK_DECK_CHOICES 5
extern const uint8_t blackjack_deck_counts[BLACKJACK_DECK_CHOICES];
struct bj_rules blackjack_chosen_rules(void);
void blackjack_count_decision(bool by_strategy);
void blackjack_count_round(void);

/* blackjack_table.c */
extern const struct ui_screen blackjack_table_screen;

/* blackjack_menus.c */
void blackjack_open_menu(void);

#endif
