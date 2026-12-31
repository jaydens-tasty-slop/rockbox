/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Keeps a game that was played: it goes behind those that are already in a
 * file of Portable Game Notation, which other chess programs read. */
#ifndef CHESS_SAVE_H
#define CHESS_SAVE_H

#include "../multiplayer/mp_record.h"
#include "chess_model.h"

#define CHESS_SAVE_FOLDER   "/Chess"
#define CHESS_SAVE_FILE     CHESS_SAVE_FOLDER "/My games.pgn"

/* `moves`: from the usual start, all legal. `winner`: 0 White, 1 Black, -1 a
 * draw, -2 still open. If it isn't saved, the file is as it was. */
enum mp_record_result chess_save_pgn(const chess_move *moves, int count,
                                     const char *white, const char *black,
                                     int winner);

#endif /* CHESS_SAVE_H */
