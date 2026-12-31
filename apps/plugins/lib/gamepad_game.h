/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A game that only takes a d-pad, on a touch player with no pad on its screen:
 * include this in its main file, below the other headers, and nothing else.
 * Opened without a gamepad it says that it needs one, and starts when one
 * connects. The edges' swipes leave that screen; in the game Home's is the
 * gamepad's PS button and Back's its Options, so a finger gets out of it too.
 * Other touches reach the game as BUTTON_TOUCHSCREEN. */
#ifndef PLUGIN_LIB_GAMEPAD_GAME_H
#define PLUGIN_LIB_GAMEPAD_GAME_H

#include "plugin.h"

#ifdef HAVE_GAMEPAD_GAMES
enum plugin_status gamepad_game_run(enum plugin_status (*game)(const void *),
                                    const void *parameter);

#ifndef GAMEPAD_GAME_LIB                /* gamepad_game.c itself */
static enum plugin_status gamepad_game_start(const void *parameter);

enum plugin_status plugin_start(const void *parameter)
{
    return gamepad_game_run(gamepad_game_start, parameter);
}
#define plugin_start gamepad_game_start
#endif

#endif
#endif
