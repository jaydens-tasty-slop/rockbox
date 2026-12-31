/***************************************************************************
*             __________               __   ___.
*   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
*   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
*   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
*   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
*                     \/            \/     \/    \/            \/
*
* This program is free software; you can redistribute it and/or
* modify it under the terms of the GNU General Public License
* as published by the Free Software Foundation; either version 2
* of the License, or (at your option) any later version.
*
* This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
* KIND, either express or implied.
*
****************************************************************************/

#ifndef _PLUGIN_LIB_PAD_GAME_H_
#define _PLUGIN_LIB_PAD_GAME_H_

#include "plugin.h"

/* Run a game in a canvas shorter than the panel with the on-screen pad
 * below it. The game builds against LCD_HEIGHT redefined to CANVAS_H (its
 * plugin_start renamed, handed to START); while it runs, rb points at a
 * copy of the plugin API, so the game's calls and pluginlib's meet ours:
 *   - button_get(), button_get_w_tmo(), get_action() and
 *     get_custom_action() redraw the controls whose state changed;
 *   - do_menu(), set_int() and set_option() give the menu the whole
 *     panel, and touch: the pad is off while they run.
 * The core turns fingers on the pad into BUTTON_PAD_* (onscreen_pad.h),
 * which the game's pad code reads. The player's own Power key comes to the
 * game as Start (PAD_MENU_KEYS in pad_keys.h), to its menus as itself. While
 * the game runs, the core's default viewport is canvas-high, so
 * lcd_clear_display() leaves the pad alone; lcd_update() sends the whole
 * framebuffer, pad included. */
enum plugin_status pad_game_run(enum plugin_status (*start)(const void *),
                                const void *parameter, int canvas_h);

/* The same in two halves, for a game that builds against the panel's height,
 * keeps to the canvas by itself, or leaves through exit(): call
 * pad_game_end() from its atexit handler. pad_game_end() does nothing without
 * a pad_game_begin(), and may be called with a menu open. */
bool pad_game_begin(int canvas_h);
void pad_game_end(void);

/* Home in a game's menu reaches the game as GO_TO_PREVIOUS (Back). A game
 * gives the variable that says whether one is running if it must know Home
 * then: Back would end the paused game (GO_TO_ROOT: do nothing), or it saves
 * it and leaves. Home never throws a game away. After pad_game_begin(). */
void pad_game_home_waits_for(const bool *is_running);

/* The whole panel and the touches for a game's own text or prompts, as menus
 * have; calls nest. */
void pad_full_ui_begin(void);
void pad_full_ui_end(void);

#endif
