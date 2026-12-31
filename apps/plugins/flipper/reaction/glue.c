/* Rockbox glue for the Flipper Reaction Game (see ../README.rockbox). */
#include "flipper_game.h"

int32_t reaction_main(void *p);

static const char *const help[] = {
    "Test your reaction time.",
    "",
    FLIPPER_HELP("Press SELECT to start, wait for the beep and \"Press OK!\", then press SELECT "
                 "as fast as you can. ",
                 "Press A to start, wait for the beep and \"Press OK!\", then press A as fast "
                 "as you can. ")
    "Your time is shown in milliseconds.",
    FLIPPER_HELP_MENU,
    NULL,
};

static const char *const credits[] = {
    "Reaction Game",
    "Copyright (c) 2023 Milk-Cool",
    "github.com/Milk-Cool/fz-reaction-game",
    "License: MIT.",
    NULL,
};

const struct flipper_game flipper_game = {
    .name = "Reaction Game",
    .entry = reaction_main,
    .help = help,
    .credits = credits,
    .hint = "Sel=start/react|Hold Sel+Up=menu",
    .data_dir = "/.rockbox/rocks/games/reaction",
    .back = FLIPPER_BACK_MENU,
    .quit = FLIPPER_QUIT_SHORT,
    .boost = 0,
};
