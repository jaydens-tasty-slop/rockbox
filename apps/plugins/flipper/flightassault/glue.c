/* Rockbox glue for the Flipper Flight Assault (see ../README.rockbox). */
#include "flipper_game.h"

int32_t flight_assault(void *p);

static const char *const help[] = {
    "Shoot the enemy ships coming from the right.",
    "",
    FLIPPER_HELP("Arrow keys move the ship, SELECT fires.", "Arrow keys move the ship, A fires."),
    "Collect shields and extra lives. The game ends when all lives are gone;",
    FLIPPER_HELP("SELECT starts a new one.", "A starts a new one."),
    FLIPPER_HELP_MENU,
    NULL,
};

static const char *const credits[] = {
    "Flight Assault",
    "Copyright (C) @evillero",
    "github.com/evillero/flight_assault",
    "License: GPL v3.",
    NULL,
};

const struct flipper_game flipper_game = {
    .name = "Flight Assault",
    .entry = flight_assault,
    .help = help,
    .credits = credits,
    .hint = "Arrows=move  Sel=fire|Hold Sel+Up=menu",
    .data_dir = "/.rockbox/rocks/games/flightassault",
    .back = FLIPPER_BACK_MENU,
    .quit = FLIPPER_QUIT_SHORT,
    .boost = 1,
};
