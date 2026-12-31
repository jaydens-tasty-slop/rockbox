/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef BLOCKDUEL_BLOCK_DRAW_H
#define BLOCKDUEL_BLOCK_DRAW_H

#include "lib/ui/ui.h"
#include "well.h"

/* `figure`: also WELL_RUBBLE. A ghost is where the piece would land. */
void draw_block(struct rect square, int figure, bool ghost);
/* All squares of a piece, for a square (0, 0) at x, y */
void draw_piece(const struct piece *piece, int x, int y, int size, bool ghost);
/* A figure in the middle of r */
void draw_preview(struct rect r, int figure, int size);
/* The other player's well: only what is taken */
void draw_small_well(struct rect r, const uint8_t *bits);

#endif /* BLOCKDUEL_BLOCK_DRAW_H */
