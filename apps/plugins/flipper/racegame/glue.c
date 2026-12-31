/* Rockbox glue for mrc19056's Race Game (see ../README.rockbox). */
#include "flipper_game.h"
#include <input/input.h>

int32_t race_game_app(void *p);

static const char *const help[] = {
    "Dodge the traffic on a three-lane road and collect coins.",
    "",
    "Left/Right change lane. "
    FLIPPER_HELP("In the menu, Up/Down choose and SELECT", "In the menu, Up/Down choose and A") FLIPPER_WRAP
    "changes the entry (Start, Sound, Night, Difficulty). "
    FLIPPER_HELP("Hold SELECT to", "Press B to") FLIPPER_WRAP
    "pause back to the menu (from the menu it exits). Shields, magnets and" FLIPPER_WRAP
    FLIPPER_HELP("fuel are power-ups. Hold SELECT+UP for half a second to open the",
                 "fuel are power-ups.") FLIPPER_WRAP
    FLIPPER_HELP("Rockbox menu.", ""),
    NULL,
};

static const char *const credits[] = {
    "Race Game",
    "Copyright (c) 2026 Mehmet Mirac ARIK.",
    "github.com/mrc19056/flipper-race-game",
    "License: MIT.",
    NULL,
};

const struct flipper_game flipper_game = {
    .name = "Race Game",
    .entry = race_game_app,
    .help = help,
    .credits = credits,
    .hint = "Hold Sel+Up=menu",
    .data_dir = "/.rockbox/rocks/games/racegame",
    .back = FLIPPER_BACK_MENU,
    .quit = FLIPPER_QUIT_LONG,
    .boost = 1,
    .sel_tap_key = InputKeyOk + 1,
    .sel_long_key = InputKeyBack + 1,
    .sel_long_ms = 400,
};
