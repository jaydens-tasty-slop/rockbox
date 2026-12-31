/* Bumble Bots for Rockbox: the sketch on the Gamebuino META layer, laid out
 * for the player's screen (Layout.h). */
#include <Gamebuino-Meta.h>
#include "Layout.h"

static const char *const help[] = {
    "Guide your bot through sixteen levels: collect what lies about, push "
    "boxes, fill gaps and use the teleports. Keep off the edges, away from "
    "the other bots and ahead of the clock.", "",
    "Left and Right turn the bot, Up drives on and Down backs up. "
    GB_HELP("SELECT", "A") " picks a level and starts it. Before that, "
    "drive the bot onto the level's number.", "",
    "Above the map: your lives, the score and the time. "
    "The score is green when it is a new best.", "",
    GB_HELP("SELECT+LEFT", "Select") " goes back to the levels.", "",
    GB_HELP_MENU,
    NULL
};

static const char *const credits[] = {
    "Bumble Bots", "",
    "Game by Erwin Bonsma, 2018.",
    "github.com/erwinbonsma/BumbleBots",
    "License: MIT.",
    NULL
};

static uint16_t framebuffer[displayW * displayH] __attribute__((aligned(4)));

extern "C" const struct gb_game gb_game = {
    "bumblebots", "Bumble Bots", help, credits,
    NULL, 0, 0, 0, 0,
    GB_VIEW_FIT, GB_RGB565, displayW, displayH, (uint8_t *)framebuffer,
    "L/R=turn  Up=go  Sel=ok|Hold Sel+Up=menu"
};

#include "BumbleBots.ino"
