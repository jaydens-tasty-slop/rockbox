/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The computer's moves in chess, by GNU Chess (chessbox's engine). It keeps a
 * board of its own, told every move in the "e2e4" form; its pawns always
 * become queens. */
#ifndef CHESS_COMPUTER_H
#define CHESS_COMPUTER_H

#include <stdbool.h>

struct chess_position;

/* A new game, the computer playing side 0 (White) or 1. `level` 0 to 4.
 * false: no memory for it. On some players this stops the music. */
bool computer_start(int side, int level);
/* The same, from a position (a game continued); without its book */
bool computer_resume(int side, int level, const struct chess_position *at);
/* A move of either side. false: the engine took it for illegal. */
bool computer_follow(int side, const char *move);
/* The computer now plays side 0 (White) or 1, in the game as it stands */
void computer_swap(int side);
/* Its move, "e7e5" (also on its own board); "" if it has none. `stop` is
 * asked while it thinks; true: play the best move found so far. */
void computer_think(char *move, int size, bool (*stop)(void));

#endif
