/* Rockbox game description for Nineteen44. */
#include <Arduino.h>
#include "../lib/ab_keys_text.h"

/* A (fire) is pressed far more often than B (barrel roll), and moving down
 * while firing must not roll, so: SELECT tapped = A (fires on release),
 * SELECT held 0.4 s = B. The first rule swallows the menu chord so it does
 * not also press a button when Up is held first. */
static const struct ab_rule keys[] = {
    {AB_P_SELECT | AB_P_UP,   0},
    {AB_P_SELECT | AB_P_LONG, AB_B_B},
    {AB_P_TAP,                AB_B_A},
    {AB_P_UP,                 AB_B_UP},
    {AB_P_DOWN,               AB_B_DOWN},
    {AB_P_LEFT,               AB_B_LEFT},
    {AB_P_RIGHT,              AB_B_RIGHT},
    {0, 0}
};

static const char *const help[] = {
    "Side-scrolling shoot-'em-up over the Pacific, 1944: destroy the enemy planes and "
    "obstacles. Watch your fuel, health and ammunition and refill them by "
    "flying over the power-ups.", "",
    "Directions: fly.", "",
    AB_HELP("Tap Select: fire (it fires on release).", "A: fire (it fires on release)."), "",
    AB_HELP("Hold Select (0.4 s): ", "B: ")
    "barrel roll, to dodge bullets and enemies.", "",
    AB_HELP_MENU,
    NULL
};

static const char *const credits[] = {
    "Nineteen44", "",
    "Simon Holmes (Filmote), 2017.", "",
    "https://github.com/filmote/Nineteen44", "",
    "License: MIT. FixedPoints library: Pharap, Apache-2.0.",
    NULL
};

extern "C" const struct ab_game ab_game = {
    "n44", "Nineteen44", help, credits, keys,
    AB_P_SELECT | AB_P_UP, 500, 400, 0, 0, NULL, 0,
    AB_KEYS_TEXT("Tap Sel=fire  Hold Sel=roll",
                 "Menu=fire  Back=roll") "|Hold Sel+Up=menu"
};
