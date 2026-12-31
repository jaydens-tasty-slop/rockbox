/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Keeps a game that was played: it goes behind those that are already in a
 * file of the Smart Game Format, which other go programs read. */
#ifndef GO_SAVE_H
#define GO_SAVE_H

#include "../multiplayer/mp_record.h"
#include "go_model.h"

#define GO_SAVE_FOLDER  "/Go"
#define GO_SAVE_FILE    GO_SAVE_FOLDER "/My games.sgf"

/* `game`: at most GO_MOVES_MAX moves. `komi` as it is written, "7.5".
 * `result`: "B+3.5", "W+R" or "" while it is open. If it isn't saved, the
 * file is as it was. */
enum mp_record_result go_save_sgf(const struct go *game, const char *komi,
                                  const char *black, const char *white,
                                  const char *result);

#endif /* GO_SAVE_H */
