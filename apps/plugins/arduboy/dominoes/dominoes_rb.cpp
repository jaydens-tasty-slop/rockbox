/* Rockbox game description for Dominoes. Default mapping: SELECT = A,
 * SELECT + DOWN = B, directions as is. */
#include <Arduino.h>

static const char *const help[] = {
    "Dominoes against the computer.", "",
    "Directions: move, choose.", "",
    AB_HELP("Select: the A button.", ""), "",
    AB_HELP("Select + Down: the B button.", ""), "",
    AB_HELP_MENU,
    NULL
};

static const char *const credits[] = {
    "Dominoes", "",
    "Press Play On Tape (Filmote).", "",
    "https://github.com/Press-Play-On-Tape/Dominoes", "",
    "License: BSD-3-Clause.",
    NULL
};

extern "C" const struct ab_game ab_game = {
    "dominoes", "Dominoes", help, credits, NULL,
    AB_P_SELECT | AB_P_UP, 500, 0, 0, 0, NULL, 0,
    "Sel=A  Sel+Down=B|Hold Sel+Up=menu"
};
