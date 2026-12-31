/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The four direction keys: the player's own, or on a touch player those of a
 * game controller and the on-screen pad. A touch player that has neither
 * sends none, and its keys here are BUTTON_NONE. */
#ifndef PLUGIN_LIB_DIRECTION_KEYS_H
#define PLUGIN_LIB_DIRECTION_KEYS_H

#include "plugin.h"

#if defined(HAVE_PAD_BUTTONS)
#define UP_KEY       BUTTON_PAD_UP
#define DOWN_KEY     BUTTON_PAD_DOWN
#define LEFT_KEY     BUTTON_PAD_LEFT
#define RIGHT_KEY    BUTTON_PAD_RIGHT
#elif defined(HAVE_TOUCHSCREEN)
#define UP_KEY       BUTTON_NONE
#define DOWN_KEY     BUTTON_NONE
#define LEFT_KEY     BUTTON_NONE
#define RIGHT_KEY    BUTTON_NONE
#else
#define UP_KEY       BUTTON_UP
#define DOWN_KEY     BUTTON_DOWN
#define LEFT_KEY     BUTTON_LEFT
#define RIGHT_KEY    BUTTON_RIGHT
#endif

#endif
