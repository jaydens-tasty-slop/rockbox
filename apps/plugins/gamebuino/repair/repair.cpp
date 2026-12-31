/* Bumble Bots Re-Pair for Rockbox: the sketch on the Gamebuino META layer,
 * laid out for the player's screen (Layout.h). */
#include <Gamebuino-Meta.h>
#include "gb_tunes.h"
#include "Layout.h"

static const char *const help[] = {
    "Pairs of bots drive around on tracks that do not meet. Extend the tracks "
    "so that the bots of each pair do, before the time is up. A bot that runs "
    "off its track, or into one that is not its match, costs a life.", "",
#ifdef HAVE_ONSCREEN_PAD
    "Touch the grid and slide to where the tile should go: it is green where it "
    "fits and extends a track. Lift the finger to place it. The tray below the "
    "grid has the tiles you can choose from.", "",
    "Give up, at the bottom left, ends the attempt when the bots can no longer "
    "meet. Menu, or a swipe in from the left edge or up from the bottom, "
    "opens this pause menu; Quit there ends the game.", "",
#else
    "The arrows move the cursor. SELECT places the tile there: it is green "
    "where it fits and extends a track. SELECT+DOWN takes the next tile of "
    "the tray, below the grid.", "",
    "SELECT+LEFT ends the attempt, when the bots can no longer meet. "
    "Held for a second it ends the game.", "",
    "Hold SELECT+UP for 0.5 s for this pause menu.", "",
#endif
    "Each tile scores 10 points, each second left 1, and each tile with a "
    "loose end costs 10. A life above three is 100 points.", "",
    "The game's song plays while Rockbox plays nothing.",
    NULL
};

static const char *const credits[] = {
    "Bumble Bots Re-Pair", "",
    "Game by Erwin Bonsma, 2020.",
    "github.com/erwinbonsma/RoboRePairGB",
    "After Robo Re-Pair, made with two others in the 2020 Global Game Jam.",
    "License: MIT.",
    NULL
};

static uint8_t framebuffer[displayW * displayH / 2] __attribute__((aligned(4)));

extern "C" const struct gb_game gb_game = {
    "repair", "Bumble Bots Re-Pair", help, credits,
    NULL, 0, 0, 0, 0,
    GB_VIEW_FIT, GB_INDEXED, displayW, displayH, framebuffer,
    "Sel=put Sel+Down=next", true, gb_tunes_fill
};

#include "RoboRePair.ino"
