/* Waternet (Gamebuino META) for Rockbox: the sketch built against the
 * Gamebuino META layer (indexed 160x128 display, note-track music). */
#include <Gamebuino-Meta.h>

static const char *const help[] = {
    "Connect all the pipes so water flows from the source through every "
    "one of them. Rotate mode: press A on a pipe to turn it. Slide mode: "
    "press A on the arrows of a row or column to shift it. Pick the mode "
    "and read the rules in the main menu's help.", "",
    GB_HELP_TURNED GB_HELP("the arrows follow the screen. ", "")
    "Arrows move the cursor or selection. " GB_HELP("SELECT (A)", "A")
    " confirms, turns or slides. "
    GB_HELP("SELECT+DOWN (B) goes back and pauses; press both keys "
            "together and let go together.", "B goes back and pauses.")
    " Progress, level locks and sound "
    "options are saved. Music and effects are the game's own tones, mixed "
    "with Rockbox playback.", "",
    GB_HELP_MENU,
    NULL
};

static const char *const credits[] = {
    "Waternet", "",
    "Game and music by Willems Davy (joyrider3774), after Net and Netslide "
    "by Simon Tatham.",
    "github.com/joyrider3774/waternet_gamebuino_meta",
    "License: MIT (c) 2022 Willems Davy.",
    NULL
};

static uint8_t framebuffer[160 * 128 / 2] __attribute__((aligned(4)));

extern "C" const struct gb_game gb_game = {
    "waternet", "Waternet", help, credits,
    NULL, 0, 0, 0, 0,
    GB_VIEW_ROT90, GB_INDEXED, 160, 128, framebuffer,
    GB_SIDEWAYS_HINT "Sel=A  Sel+Down=B|Hold Sel+Up=menu"
};

#include "waternet.ino"
