/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the files of solitaire share: the state that is saved, and the
 * screens. */
#ifndef SOLITAIRE_H
#define SOLITAIRE_H

#include "lib/ui/ui.h"
#include "card_texts.h"
#include "solitaire_rules.h"

struct solitaire_settings {
    uint8_t draw_three;
    uint8_t winnable_only;
    uint8_t automatic;          /* cards go up when nothing needs them */
    uint8_t show_status;        /* the time and the moves */
    uint8_t four_colors;
};

/* Kept apart for drawing one card and three */
struct solitaire_record {
    uint32_t played, won;
    uint32_t streak, best_streak;
    uint32_t best_seconds;      /* 0: none yet */
    uint32_t fewest_moves;
};

struct solitaire_save {
    struct solitaire_settings settings;
    struct solitaire_record records[2];
    uint32_t random;
    uint32_t seconds;           /* played in this game */
    uint8_t in_play;            /* a first move was made and it isn't won */
    struct solitaire game;
};

extern struct solitaire_save solitaire;

/* solitaire.c: a new game, the one in play being lost */
void solitaire_start_deal(uint32_t deal);
void solitaire_start_new_deal(void);
void solitaire_count_first_move(void);
void solitaire_count_win(void);

/* solitaire_table.c */
extern const struct ui_screen solitaire_table_screen;
void solitaire_table_deal(void);            /* deal the cards out */

/* solitaire_win.c: after the last card */
void solitaire_show_win(void);

/* solitaire_menus.c */
void solitaire_open_menu(void);
void solitaire_open_records(void);

#endif
