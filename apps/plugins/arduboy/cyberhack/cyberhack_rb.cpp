/* Rockbox game description for Cyberhack. Default mapping: SELECT = A,
 * SELECT + DOWN = B, directions as is. */
#include <Arduino.h>

static const char *const help[] = {
    "A stealth and hacking game.", "",
    "Directions: move, choose.", "",
    AB_HELP("Select: the A button.", ""), "",
    AB_HELP("Select + Down: the B button.", ""), "",
    AB_HELP_MENU,
    NULL
};

static const char *const credits[] = {
    "Cyberhack", "",
    "Press Play On Tape, 2021: Filmote (code), Vampirics (graphics).", "",
    "https://github.com/Press-Play-On-Tape/Cyberhack", "",
    "License: BSD-3-Clause.",
    NULL
};

extern "C" const struct ab_game ab_game = {
    "cyberhack", "Cyberhack", help, credits, NULL,
    AB_P_SELECT | AB_P_UP, 500, 0, 0, 0, NULL, 0,
    "Sel=A  Sel+Down=B|Hold Sel+Up=menu"
};
