/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The score of any game: points up and down, rounds, and who leads. Plain C.
 * As with darts, the list of steps is what counts, and the table follows
 * from it. */
#ifndef SCORE_GAME_H
#define SCORE_GAME_H

#include <stdbool.h>
#include <stdint.h>
#include "score_darts.h"                /* MAX_PLAYERS */

#define MAX_STEPS    512
#define MAX_AMOUNT   9999
#define MAX_SCORE    99999
#define LAST_ROUND   999

/* The layout of these is the file's */
struct game_rules {
    int16_t target;             /* 0: none */
    uint8_t players;
    uint8_t lowest_wins;
};

struct step { int16_t amount; uint8_t player; };
#define NEXT_ROUND 0xff                 /* in place of a player */

struct game_table {
    int32_t scores[MAX_PLAYERS];
    int32_t this_round[MAX_PLAYERS];    /* what of it came in this round */
    uint16_t round;                     /* 1 is the first */
};

struct game {
    struct game_rules rules;
    struct game_table table;
    struct game_table oldest;           /* before the first step kept */
    uint16_t step_count;
    struct step steps[MAX_STEPS];
};

void game_start(struct game *game, struct game_rules rules);
/* false: the score would be out of range */
bool game_add(struct game *game, int player, int amount);
bool game_next_round(struct game *game);
/* The last step, a round's end too. false: there is none */
bool game_undo(struct game *game);

/* A bit for each player with the best score; 0: all are the same */
unsigned game_leaders(const struct game *game);
/* Somebody has reached the target: a bit for each player who wins, else 0.
 * If the lowest wins the target ends the game and the lowest has won it. */
unsigned game_winners(const struct game *game);

/* The table after step `index` */
struct game_table game_table_at(const struct game *game, int index);

/* For a game from a file: checks it, and works the table out again */
bool game_restore(struct game *game);

#endif
