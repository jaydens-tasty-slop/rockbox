/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Moves as people write them ("Nbxd7+"), and what they do. Plain C. */
#ifndef SAN_H
#define SAN_H

#include "chess_model.h"

#define SAN_SIZE        10      /* "Qa1xb2+", "exd8=Q#" and room */

/* The legal move that `text` means; false if there is none, or more than one.
 * Also takes "0-0", "e2-e4", "e7e8q" and the like. */
bool san_find(const struct chess_position *position, const char *text,
              chess_move *move);

/* Writes a legal move, and makes it */
void san_play(struct chess *game, chess_move move, char *text);
/* `move` is legal in `before` */
void san_write(const struct chess *before, chess_move move, char *text);

/* What a move does, for a caller that words it in another language */
struct san_parts
{
    enum { SAN_NO_CASTLING, SAN_KING_SIDE, SAN_QUEEN_SIDE } castling;
    int kind;                   /* CHESS_PAWN and so on */
    int taken;                  /* the kind of the piece, 0 for none */
    int promotion;              /* the kind it becomes, 0 for none */
    char square[3];             /* where it goes: "d7" */
    bool in_passing, check, mate;
};
void san_describe(const struct chess *before, chess_move move,
                  struct san_parts *parts);

#endif /* SAN_H */
