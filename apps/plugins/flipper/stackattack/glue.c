/* Rockbox glue for Negenii's Stack Attack (see ../README.rockbox). */
#include "flipper_game.h"

int32_t stack_attack_app(void *p);

static const char *const help[] = {
    "Push crates, fill rows, don't get crushed.",
    "",
    FLIPPER_HELP("Left/Right walk and push a crate; SELECT or UP jumps. ",
                 "Left/Right walk and push a crate; A or UP jumps. ")
    "A full row" FLIPPER_WRAP
    "clears and brings another crane. "
    FLIPPER_HELP("Holding SELECT pauses (Continue,", "B pauses (Continue,") FLIPPER_WRAP
    FLIPPER_HELP("Options, Menu); in Options SELECT switches a setting, hold SELECT to",
                 "Options, Menu); in Options A switches a setting, press B to") FLIPPER_WRAP
    FLIPPER_HELP("go back. Hold SELECT+UP for half a second to open this menu.", "go back."),
    NULL,
};

static const char *const credits[] = {
    "Stack Attack",
    "Copyright (c) 2026 Evgeny Ugreninov.",
    "github.com/Negenii/flipper-stack-attack",
    "License: MIT.",
    NULL,
};

const struct flipper_game flipper_game = {
    .name = "Stack Attack",
    .entry = stack_attack_app,
    .help = help,
    .credits = credits,
    .hint = "Sel/Up=jump|Hold Sel+Up=menu",
    .data_dir = "/.rockbox/rocks/games/stackattack",
    .back = FLIPPER_BACK_PASS_OK,
    .quit = FLIPPER_QUIT_LONG,
    .boost = 1,
    .up_is_ok = 1,
};
