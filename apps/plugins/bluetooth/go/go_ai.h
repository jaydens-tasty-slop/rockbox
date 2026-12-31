/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The computer's go: random games played to the end from each possible move
 * (Monte-Carlo playouts), the move whose games are won most often chosen.
 * Plain C, no drawing, tested natively. 9x9 at most: its tables are that big,
 * and bigger boards would need far more games than a player has time for.
 *
 * It thinks in steps, so a screen can show itself between them and stop at a
 * time limit or when asked: go_ai_begin(), then go_ai_think() until the time
 * is up, then go_ai_choice(). One position at a time.
 */
#ifndef GO_AI_H
#define GO_AI_H

#include <stdbool.h>
#include <stdint.h>
#include "go_model.h"

#define GO_AI_SIZE_MAX 9

/* Think about `game`'s next move, for the player to move. White gets
 * komi_halves / 2 points. False for a board over GO_AI_SIZE_MAX. */
bool go_ai_begin(const struct go *game, int komi_halves, uint32_t seed);
/* Play `playouts` more games; returns how many were played in all */
int go_ai_think(int playouts);
/* The best move so far: a point, or GO_PASS */
int go_ai_choice(void);
/* How often the chosen move won, 0..100 */
int go_ai_win_percent(void);

/* For the marking after two passes: `dead` gets 1 for each stone the games
 * so far left to the other colour */
void go_ai_dead(uint8_t *dead);

#endif /* GO_AI_H */
