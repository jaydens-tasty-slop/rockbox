/* Rockbox glue for the Flipper Bounce (see ../README.rockbox). */
#include "flipper_game.h"

int32_t bounce_app(void *p);

static const char *const help[] = {
    "Roll the ball, jump, collect every ring to open the exit.",
    "Avoid thorns and spikers.",
    "",
    FLIPPER_HELP("LEFT / RIGHT roll, UP or SELECT jump. SELECT starts and confirms.",
                 "LEFT / RIGHT roll, UP or A jump. A starts and confirms."),
    FLIPPER_HELP_MENU,
    NULL,
};

static const char *const credits[] = {
    "Bounce (Ring Bounce)",
    "Copyright (c) 2026 Tom Varghese",
    "github.com/tomxposed/flipper-bounce",
    "License: MIT.",
    NULL,
};

const struct flipper_game flipper_game = {
    .name = "Ring Bounce",
    .entry = bounce_app,
    .help = help,
    .credits = credits,
    .hint = "L/R=roll  Up/Sel=jump|Hold Sel+Up=menu",
    .data_dir = "/.rockbox/rocks/games/ringbounce",
    .back = FLIPPER_BACK_MENU,
    .quit = FLIPPER_QUIT_SHORT,
    .boost = 1,
};
