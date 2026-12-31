/* SPDX-License-Identifier: GPL-2.0-or-later */
/* How each game is played by touch. The games know a mouse with two buttons:
 * a tap is the first, a held finger the second. The help says the same in
 * words: PUZZLES_HOW and PUZZLES_TAP in lang/english.lang. */
#include "touch.h"
#include "icon_bar.h"

static const struct game_input games[] = {
    { "Black Box", GAME_RAISED, &picture_lock, 50 },
    { "Bridges", GAME_DRAGS | GAME_HAS_HINT, &picture_mark, 50 },
    { "Cube", GAME_COARSE, NULL, 0 },
    { "Dominosa", GAME_SMALL_PARTS, &picture_mark, 60 },
    { "Fifteen", GAME_HAS_HINT | GAME_RAISED, NULL, 45 },
    { "Filling", GAME_DRAGS, NULL, 45 },
    { "Flip", GAME_RAISED, NULL, 45 },
    { "Flood", GAME_FIXED_HUES | GAME_COARSE, NULL, 45 },
    { "Galaxies", GAME_SMALL_PARTS | GAME_DRAGS | GAME_DRAGS_SECOND |
      GAME_HAS_HINT, NULL, 90 },
    { "Group", GAME_DRAGS | GAME_PENCIL, &picture_pencil, 40 },
    { "Guess", GAME_DRAGS | GAME_FIXED_COLORS | GAME_FIXED_HUES |
      GAME_HAS_HINT, &picture_mark, 0 },
    { "Inertia", GAME_COARSE | GAME_RAISED, NULL, 0 },
    { "Keen", GAME_PENCIL, &picture_pencil, 45 },
    { "Light Up", GAME_FIXED_COLORS, &picture_mark, 45 },
    { "Loopy", GAME_SMALL_PARTS, &picture_mark, 40 },
    { "Magnets", 0, &picture_mark, 10 },
    { "Map", GAME_DRAGS | GAME_FIXED_HUES, &picture_pencil, 80 },
    { "Mines", GAME_RAISED, &picture_flag, 0 },
    { "Mosaic", GAME_DRAGS | GAME_FIXED_COLORS, &picture_mark, 45 },
    { "Net", GAME_DRAGS, &picture_lock, 0 },
    { "Netslide", GAME_RAISED, &picture_other_way, 0 },
    { "Palisade", GAME_SMALL_PARTS, &picture_mark, 0 },
    { "Pattern", GAME_DRAGS | GAME_FIXED_COLORS, &picture_mark, 60 },
    { "Pearl", GAME_DRAGS | GAME_HAS_HINT | GAME_FIXED_COLORS,
      &picture_mark, 40 },
    { "Pegs", GAME_DRAGS | GAME_RAISED, NULL, 45 },
    { "Range", GAME_FIXED_COLORS | GAME_HAS_HINT, &picture_mark, 45 },
    { "Rectangles", GAME_DRAGS, &picture_mark, 0 },
    { "Same Game", GAME_FIXED_HUES, NULL, 45 },
    { "Signpost", GAME_DRAGS, &picture_mark, 45, 0, 11 },
    { "Singles", GAME_FIXED_COLORS, &picture_mark, 45 },
    { "Sixteen", GAME_RAISED, &picture_other_way, 0 },
    { "Slant", 0, &picture_other_way, 40 },
    { "Slide", GAME_DRAGS | GAME_RAISED, NULL, 45 },
    { "Sokoban", GAME_COARSE | GAME_RAISED, NULL, 90 },
    { "Solo", GAME_PENCIL, &picture_pencil, 45 },
    { "Tents", GAME_DRAGS, &picture_mark, 10 },
    { "Towers", GAME_PENCIL, &picture_pencil, 10 },
    { "Train Tracks", GAME_DRAGS | GAME_SMALL_PARTS, &picture_mark, 0 },
    { "Twiddle", GAME_RAISED, &picture_other_way, 45 },
    { "Undead", GAME_PENCIL, &picture_pencil, 0 },
    { "Unequal", GAME_PENCIL | GAME_HAS_HINT, &picture_pencil, 45 },
    { "Unruly", GAME_FIXED_COLORS, &picture_mark, 45 },
    { "Untangle", GAME_DRAGS | GAME_COARSE, NULL, 0, 1 },
};

const struct game_input *game_input(void)
{
    static const struct game_input plain;

    for (unsigned i = 0; i < ARRAYLEN(games); i++)
        if (!strcmp(games[i].name, thegame.name))
            return &games[i];
    return &plain;
}
