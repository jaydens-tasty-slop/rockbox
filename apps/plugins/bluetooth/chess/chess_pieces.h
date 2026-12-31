/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef CHESS_PIECES_H
#define CHESS_PIECES_H

#include "lib/ui/ui.h"

/* A square's piece (chess_model.h), filling r */
void chess_draw_piece(struct rect r, uint8_t piece);

#endif
