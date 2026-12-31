/* Rockbox game description for Kung Fu Escape. In the game A = kick (a flying
 * kick when running), B = punch, and with Down held they are the crouching
 * kick and punch. SELECT tapped = B, SELECT held = A; with Down the same
 * (Down stays pressed). */
#include <Arduino.h>
#include "../lib/ab_keys_text.h"

static const struct ab_rule keys[] = {
    {AB_P_SELECT | AB_P_DOWN | AB_P_LONG, AB_B_A | AB_B_DOWN},
    {AB_P_SELECT | AB_P_DOWN,             AB_B_B | AB_B_DOWN},
    {AB_P_SELECT | AB_P_LONG,             AB_B_A},
    {AB_P_TAP,                            AB_B_B},
    {AB_P_UP,                             AB_B_UP},
    {AB_P_DOWN,                           AB_B_DOWN},
    {AB_P_LEFT,                           AB_B_LEFT},
    {AB_P_RIGHT,                          AB_B_RIGHT},
    {0, 0}
};

static const char *const help[] = {
    "Fight your way through the stick figure gang to the exit.", "",
    "Left/Right: run.", "",
    "Down: crouch.", "",
    AB_HELP("Tap Select: punch.", "B: punch."), "",
    AB_HELP("Hold Select for 0.4 s: kick (a flying kick while running).",
            "A: kick (a flying kick while running)."), "",
    AB_HELP(AB_KEYS_TEXT("Select + Down: ", "Down + Back: "), "B + Down: ")
    "crouching punch; hold it for a crouching kick.", "",
    AB_HELP_MENU,
    NULL
};

static const char *const credits[] = {
    "Kung Fu Escape", "",
    "MrSazazel.", "",
    "https://github.com/MrSazazel/Kung_Fu_Escape", "",
    "ArdBitmap by Ignacio Vina (Apache-2.0).", "",
    "License: MIT.",
    NULL
};

extern "C" const struct ab_game ab_game = {
    "kungfuescape", "Kung Fu Escape", help, credits, keys,
    AB_P_SELECT | AB_P_UP, 500, 400, 120, 0, NULL, 0,
    AB_KEYS_TEXT("Tap Sel=punch Hold=kick|Sel+Down=crouch Sel+Up=menu",
                 "Back=punch Menu=kick|Down+Back=crouch|Hold Center=menu")
};
