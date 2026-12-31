/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Compiled for each game, with its texts: puzzles.make defines TEXTS_FOR_ and
 * the game's name */
#include "plugin.h"
#include "plugintexts/puzzles.h"
#if defined(D30_SL6806) && defined(TEXTS_FOR_solo)
#define TEXTS_STAY_ENGLISH      /* it has no memory for others */
#endif
#include "plugintexts/puzzles_english.h"
