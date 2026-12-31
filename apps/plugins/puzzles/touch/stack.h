/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The stack the puzzles run on. The searches for a new puzzle go deeper than
 * a small player's main stack has room for. */
#ifndef PUZZLES_STACK_H
#define PUZZLES_STACK_H

#include "src/puzzles.h"

/* How large it is, on a player with this much memory for plugins */
size_t puzzle_stack_size(size_t free);
/* What has become of a choice of another size or kind: false if none was
 * `chosen`, or if it needs more stack or heap than there is: then it says so,
 * and the params from `before` are back. Frees those. */
bool accept_kind(midend *puzzle, game_params *before, bool chosen);

#endif
