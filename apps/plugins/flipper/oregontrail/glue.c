/* Rockbox glue for jlaughter's Oregon Trail (see ../README.rockbox). */
#include "flipper_game.h"
#include <input/input.h>

int32_t oregon_trail_app(void *p);

static const char *const help[] = {
    "Travel the Oregon Trail: keep your party alive for 2000 miles.",
    "",
    "Direction keys choose and act (on the trail: Right hunts, Down shows" FLIPPER_WRAP
    "the map, Left rests). "
    FLIPPER_HELP("Tap SELECT to confirm or travel a day; hold",
                 "Press A to confirm or travel a day; press B") FLIPPER_WRAP
    FLIPPER_HELP("SELECT to go back or open the exit prompt. Hold SELECT+UP for half a",
                 "to go back or open the exit prompt.") FLIPPER_WRAP
    FLIPPER_HELP("second to open this menu (Quit is here).", ""),
    NULL,
};

static const char *const credits[] = {
    "Oregon Trail",
    "Copyright (c) 2026 jlaughter.",
    "github.com/xMasterX/all-the-plugins, non_catalog_apps/oregon_trail",
    "License: MIT.",
    NULL,
};

const struct flipper_game flipper_game = {
    .name = "Oregon Trail",
    .entry = oregon_trail_app,
    .help = help,
    .credits = credits,
    .hint = "Sel=ok  Hold Sel=back|Hold Sel+Up=menu",
    .data_dir = "/.rockbox/rocks/games/oregontrail",
    .back = FLIPPER_BACK_MENU,
    .quit = FLIPPER_QUIT_SHORT,
    .boost = 1,
    .sel_tap_key = InputKeyOk + 1,
    .sel_long_key = InputKeyBack + 1,
    .sel_long_ms = 400,
};
