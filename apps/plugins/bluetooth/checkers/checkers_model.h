/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The rules of checkers (English draughts) and the computer's play. Plain C,
 * no drawing, tested natively.
 *
 * The 32 dark squares are numbered from the first player's side: 0 to 3 in
 * that player's back row from the left, 28 to 31 in the far one. The first
 * player's men move towards the far row. A move is the square it starts from
 * and each square it lands on: one for a step, one for every piece taken in
 * a jump.
 *
 * Men step and take forward only, kings both ways, one square at a time.
 * Taking is compulsory, a jump goes on while it can, and a man that reaches
 * the far row is crowned and stops there. A player with no move left loses;
 * 40 moves each without a man moving or a piece taken is a draw.
 */
#ifndef CHECKERS_MODEL_H
#define CHECKERS_MODEL_H

#include <stdbool.h>
#include <stdint.h>

#define CHECKERS_SQUARES    32
#define CHECKERS_SIDE       8       /* squares along an edge, dark and light */
#define CHECKERS_PATH_MAX   12      /* landings: a jump takes 12 at most */
#define CHECKERS_MOVES_MAX  64      /* more than a position ever has */
#define CHECKERS_QUIET_DRAW 80      /* moves of both players */

/* A square's piece: these bits, or 0 */
#define CHECKERS_PIECE      1
#define CHECKERS_KING       2
#define CHECKERS_SECOND     4       /* the second player's */

struct checkers_move
{
    uint8_t from;
    uint8_t length;                 /* landings in `to` */
    uint8_t to[CHECKERS_PATH_MAX];
};

struct checkers
{
    uint8_t square[CHECKERS_SQUARES];
    int to_move;                    /* 0: the first player, 1: the second */
    int quiet;                      /* moves since a man moved or one was taken */
};

enum checkers_end { CHECKERS_PLAYING, CHECKERS_FIRST_WON, CHECKERS_SECOND_WON,
                    CHECKERS_DRAW };

void checkers_start(struct checkers *game);

/* The dark square at a column and row of the board (0, 0 is the first
 * player's left corner), or -1 for a light one */
int checkers_square_at(int column, int row);
void checkers_place(int square, int *column, int *row);

int checkers_side_of(uint8_t piece);        /* 0 or 1; the piece is not 0 */

/* Every legal move of the player to move; only jumps when there is one */
int checkers_moves(const struct checkers *game, struct checkers_move *moves);
bool checkers_is_legal(const struct checkers *game,
                       const struct checkers_move *move);
/* A legal move: the board after it, the next player to move */
void checkers_play(struct checkers *game, const struct checkers_move *move);
enum checkers_end checkers_end(const struct checkers *game);

/* The computer's move for the player to move, searching `depth` moves ahead
 * (each player's counts) and about `budget` positions at most. `random`
 * chooses between moves as good as each other. `stop`, or NULL, is asked every
 * 64 positions: true makes it choose soon. The game must not be over. */
struct checkers_move checkers_think(const struct checkers *game, int depth,
                                    long budget, uint32_t random,
                                    bool (*stop)(void));

#endif /* CHECKERS_MODEL_H */
