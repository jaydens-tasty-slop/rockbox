/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A well of falling blocks: Rockblox's rules (apps/plugins/rockblox.c, by Eli
 * Sherer and Björn Stenberg) without the drawing, and lines that come from
 * the other player. Plain C. Row 0 is at the top. */
#ifndef BLOCKDUEL_WELL_H
#define BLOCKDUEL_WELL_H

#include <stdbool.h>
#include <stdint.h>

#define WELL_WIDTH      10
#define WELL_HEIGHT     20
#define FIGURES         7
#define FIGURE_BLOCKS   4

/* What a square holds: a figure's number, or */
enum { WELL_RUBBLE = FIGURES, WELL_EMPTY };

struct piece
{
    int figure, turn;
    int x, y;
};

struct well
{
    uint8_t squares[WELL_HEIGHT][WELL_WIDTH];
    struct piece piece;
    int next;
    uint32_t random;            /* the pieces to come: the same on both sides
                                 * from the same seed */
    int lines;
    int threat;                 /* lines that rise with the next landing */
    bool full;                  /* no room for a new piece: lost */
};

struct landing
{
    int cleared;
    int attack;                 /* lines for the other side */
};

void well_start(struct well *well, uint32_t seed);
/* The i-th square of a piece; it may be outside the well */
void piece_square(const struct piece *piece, int i, int *x, int *y);
int figure_turns(int figure);
bool well_fits(const struct well *well, const struct piece *piece);
/* true: it moved */
bool well_move(struct well *well, int across, int down);
bool well_turn(struct well *well);
/* Where the piece would come to rest */
struct piece well_resting(const struct well *well);
/* The piece stays where it is; lines go, rubble rises, the next one comes */
struct landing well_land(struct well *well);
void well_threaten(struct well *well, int lines);

/* The occupied squares, for the other player's small picture */
#define WELL_PACKED ((WELL_WIDTH * WELL_HEIGHT + 7) / 8)
void well_pack(const struct well *well, uint8_t *bits);
bool well_packed_square(const uint8_t *bits, int x, int y);

/* ---- well_computer.c ---- */
/* Where the computer wants the piece: its turn, and x */
struct piece well_best_place(const struct well *well);

#endif /* BLOCKDUEL_WELL_H */
