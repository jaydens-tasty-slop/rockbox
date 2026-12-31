/* Rockbox game description for Trials of Astarok. Default mapping: SELECT = A,
 * SELECT + DOWN = B, directions as is. */
#include <Arduino.h>

static const char *const help[] = {
    "A top-down action adventure.", "",
    "Directions: move, choose.", "",
    AB_HELP("Select: the A button.", ""), "",
    AB_HELP("Select + Down: the B button.", ""), "",
    AB_HELP_MENU,
    NULL
};

static const char *const credits[] = {
    "Trials of Astarok", "",
    "Press Play On Tape (Vampirics and Filmote).", "",
    "Particle effect after New Blocks on the Kid by Kevin Bates.", "",
    "https://github.com/Press-Play-On-Tape/TrialsOfAstarok", "",
    "License: BSD-3-Clause.",
    NULL
};

extern "C" const struct ab_game ab_game = {
    "trialsofastarok", "Trials of Astarok", help, credits, NULL,
    AB_P_SELECT | AB_P_UP, 500, 0, 0, 0, NULL, 0,
    "Sel=A  Sel+Down=B|Hold Sel+Up=menu"
};
