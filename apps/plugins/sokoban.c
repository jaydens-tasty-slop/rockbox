/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2002 Eric Linenberg
 * February 2003: Robert Hak performs a cleanup/rewrite/feature addition.
 *                Eric smiles.  Bjorn cries.  Linus say 'huh?'.
 * March 2007: Sean Morrisey performs a major rewrite/feature addition.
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
#include "plugin.h"

/* Touch players with the plugin UI library have a front of their own, at the
 * end */
#if defined(HAVE_TOUCHSCREEN) && defined(HAVE_MODERN_PLUGINS)
#define NATIVE_TOUCH
#include "lang.h"
#include "lib/ui/ui.h"
#include "plugintexts/sokoban.h"
#include "plugintexts/sokoban_english.h"
#define TEXT(id, english) ui_tr(id)
#else
#include "lib/playback_control.h"
#define TEXT(id, english) english
#endif

#define SOKOBAN_TITLE        "Sokoban"

#define SOKOBAN_LEVELS_FILE  PLUGIN_GAMES_DIR "/sokoban.levels"
#define SOKOBAN_SAVE_FILE    PLUGIN_GAMES_DATA_DIR "/sokoban.save"

#ifdef APPLICATION
#define SOKOBAN_SAVE_FOLDER  PLUGIN_GAMES_DATA_DIR
#else
#define SOKOBAN_SAVE_FOLDER  "/games"
#endif

#ifdef NATIVE_TOUCH
/* The board scrolls, so a level can be larger than the screen */
#define ROWS 40
#define COLS 40
#else
#include "pluginbitmaps/sokoban_tiles.h"
#include "lib/key_words.h"
#define SOKOBAN_TILESIZE BMPWIDTH_sokoban_tiles

/* If tilesize is 0 (which it is during dependency generation) gcc will abort
   (div by 0) and this plugin won't get any dependencies
*/
#if SOKOBAN_TILESIZE < 1
#define SOKOBAN_TILESIZE 10
#endif

/* SOKOBAN_TILESIZE is the number of pixels for each block.
 * Set dynamically so all targets can support levels
 * that fill their entire screen, less the stat box.
 * 16 rows & 20 cols minimum */
#if LCD_WIDTH > LCD_HEIGHT /* horizontal layout*/
#define ROWS (LCD_HEIGHT/SOKOBAN_TILESIZE)
#if (LCD_WIDTH+4) >= (20*SOKOBAN_TILESIZE+40) /* wide or narrow stats box */
#define COLS ((LCD_WIDTH-40)/SOKOBAN_TILESIZE)
#else
#define COLS ((LCD_WIDTH-32)/SOKOBAN_TILESIZE)
#endif
#else /* vertical layout*/
#define ROWS ((LCD_HEIGHT-25)/SOKOBAN_TILESIZE)
#define COLS (LCD_WIDTH/SOKOBAN_TILESIZE)
#endif
#endif /* !NATIVE_TOUCH */

/* size of code+bss */
#define CODE_SIZE 0x5000 /* 20k */

#define CODE_AND_UNDO_SIZE (CODE_SIZE+0x1000) /* + 4k */

/* Use either all but code & undo of the plugin buffer for level data
 * or 128k, which ever is less */
#if CONFIG_KEYPAD == YP3_PAD
/* Keep the YP3 module small. */
#define MAX_LEVEL_DATA       0x1000
#define MAX_LEVELS           MAX_LEVEL_DATA/70
#define MAX_UNDOS            0x1000
#elif defined(NATIVE_TOUCH)
/* Room for the UI library beside them. A longer level set is read in parts. */
#define MAX_LEVEL_DATA       0x4000
#define MAX_LEVELS           MAX_LEVEL_DATA/70
#define MAX_UNDOS            0x4000
#else
#if PLUGIN_BUFFER_SIZE - CODE_AND_UNDO_SIZE < 0x20000
#define MAX_LEVEL_DATA       (PLUGIN_BUFFER_SIZE - CODE_AND_UNDO_SIZE)
#else
#define MAX_LEVEL_DATA       0x20000
#endif

/* Number of levels for which to allocate buffer indexes */
#define MAX_LEVELS           MAX_LEVEL_DATA/70

/* Use remaining plugin buffer (- code prog) for undo, up to 64k */
#if PLUGIN_BUFFER_SIZE - MAX_LEVEL_DATA - CODE_SIZE > 0x10000
#define MAX_UNDOS            0x10000
#else
#define MAX_UNDOS            (PLUGIN_BUFFER_SIZE - MAX_LEVEL_DATA - CODE_SIZE)
#endif
#endif

/* Move/push definitions for undo */
#define SOKOBAN_PUSH_LEFT    'L'
#define SOKOBAN_PUSH_RIGHT   'R'
#define SOKOBAN_PUSH_UP      'U'
#define SOKOBAN_PUSH_DOWN    'D'
#define SOKOBAN_MOVE_LEFT    'l'
#define SOKOBAN_MOVE_RIGHT   'r'
#define SOKOBAN_MOVE_UP      'u'
#define SOKOBAN_MOVE_DOWN    'd'

#define SOKOBAN_MOVE_DIFF    (SOKOBAN_MOVE_LEFT-SOKOBAN_PUSH_LEFT)
#define SOKOBAN_MOVE_MIN     SOKOBAN_MOVE_DOWN

#ifndef NATIVE_TOUCH
/* variable button definitions */
#if (CONFIG_KEYPAD == IRIVER_H100_PAD) || \
    (CONFIG_KEYPAD == IRIVER_H300_PAD)
#define SOKOBAN_LEFT BUTTON_LEFT
#define SOKOBAN_RIGHT BUTTON_RIGHT
#define SOKOBAN_UP BUTTON_UP
#define SOKOBAN_DOWN BUTTON_DOWN
#define SOKOBAN_MENU BUTTON_OFF
#define SOKOBAN_UNDO BUTTON_REC
#define SOKOBAN_REDO BUTTON_MODE
#define SOKOBAN_LEVEL_DOWN (BUTTON_ON | BUTTON_DOWN)
#define SOKOBAN_LEVEL_REPEAT BUTTON_ON
#define SOKOBAN_LEVEL_UP (BUTTON_ON | BUTTON_UP)
#define SOKOBAN_PAUSE BUTTON_ON
#define BUTTON_SAVE BUTTON_MODE
#define BUTTON_SAVE_NAME "MODE"

#define SOKOBAN_RC_MENU BUTTON_RC_STOP

#elif (CONFIG_KEYPAD == IPOD_4G_PAD) || \
      (CONFIG_KEYPAD == IPOD_3G_PAD) || \
      (CONFIG_KEYPAD == IPOD_1G2G_PAD)
#define SOKOBAN_LEFT BUTTON_LEFT
#define SOKOBAN_RIGHT BUTTON_RIGHT
#define SOKOBAN_UP BUTTON_MENU
#define SOKOBAN_DOWN BUTTON_PLAY
#define SOKOBAN_MENU (BUTTON_SELECT | BUTTON_REPEAT)
#define SOKOBAN_UNDO_PRE BUTTON_SELECT
#define SOKOBAN_UNDO (BUTTON_SELECT | BUTTON_REL)
#define SOKOBAN_REDO (BUTTON_SELECT | BUTTON_PLAY)
#define SOKOBAN_LEVEL_DOWN (BUTTON_SELECT | BUTTON_LEFT)
#define SOKOBAN_LEVEL_UP (BUTTON_SELECT | BUTTON_RIGHT)
#define SOKOBAN_PAUSE BUTTON_SELECT
#define BUTTON_SAVE BUTTON_SELECT
#define BUTTON_SAVE_NAME "SELECT"

/* FIXME: if/when simultaneous button presses work for X5/M5,
 * add level up/down */
#elif CONFIG_KEYPAD == IAUDIO_X5M5_PAD
#define SOKOBAN_LEFT BUTTON_LEFT
#define SOKOBAN_RIGHT BUTTON_RIGHT
#define SOKOBAN_UP BUTTON_UP
#define SOKOBAN_DOWN BUTTON_DOWN
#define SOKOBAN_MENU BUTTON_POWER
#define SOKOBAN_UNDO_PRE BUTTON_SELECT
#define SOKOBAN_UNDO (BUTTON_SELECT | BUTTON_REL)
#define SOKOBAN_LEVEL_REPEAT BUTTON_REC
#define SOKOBAN_REDO BUTTON_PLAY
#define SOKOBAN_PAUSE BUTTON_PLAY
#define BUTTON_SAVE BUTTON_SELECT
#define BUTTON_SAVE_NAME "SELECT"

#elif CONFIG_KEYPAD == IRIVER_H10_PAD
#define SOKOBAN_LEFT BUTTON_LEFT
#define SOKOBAN_RIGHT BUTTON_RIGHT
#define SOKOBAN_UP BUTTON_SCROLL_UP
#define SOKOBAN_DOWN BUTTON_SCROLL_DOWN
#define SOKOBAN_MENU BUTTON_POWER
#define SOKOBAN_UNDO_PRE BUTTON_REW
#define SOKOBAN_UNDO (BUTTON_REW | BUTTON_REL)
#define SOKOBAN_REDO BUTTON_FF
#define SOKOBAN_LEVEL_DOWN (BUTTON_PLAY | BUTTON_SCROLL_DOWN)
#define SOKOBAN_LEVEL_REPEAT (BUTTON_PLAY | BUTTON_RIGHT)
#define SOKOBAN_LEVEL_UP (BUTTON_PLAY | BUTTON_SCROLL_UP)
#define SOKOBAN_PAUSE BUTTON_PLAY
#define BUTTON_SAVE BUTTON_PLAY
#define BUTTON_SAVE_NAME "PLAY"

#elif CONFIG_KEYPAD == GIGABEAT_PAD
#define SOKOBAN_LEFT BUTTON_LEFT
#define SOKOBAN_RIGHT BUTTON_RIGHT
#define SOKOBAN_UP BUTTON_UP
#define SOKOBAN_DOWN BUTTON_DOWN
#define SOKOBAN_MENU BUTTON_POWER
#define SOKOBAN_UNDO BUTTON_SELECT
#define SOKOBAN_REDO BUTTON_A
#define SOKOBAN_LEVEL_DOWN BUTTON_VOL_DOWN
#define SOKOBAN_LEVEL_REPEAT BUTTON_MENU
#define SOKOBAN_LEVEL_UP BUTTON_VOL_UP
#define SOKOBAN_PAUSE BUTTON_SELECT
#define BUTTON_SAVE BUTTON_SELECT
#define BUTTON_SAVE_NAME "SELECT"

#elif CONFIG_KEYPAD == SANSA_E200_PAD
#define SOKOBAN_LEFT BUTTON_LEFT
#define SOKOBAN_RIGHT BUTTON_RIGHT
#define SOKOBAN_UP BUTTON_UP
#define SOKOBAN_DOWN BUTTON_DOWN
#define SOKOBAN_MENU BUTTON_POWER
#define SOKOBAN_UNDO_PRE BUTTON_SELECT
#define SOKOBAN_UNDO (BUTTON_SELECT | BUTTON_REL)
#define SOKOBAN_REDO BUTTON_REC
#define SOKOBAN_LEVEL_DOWN (BUTTON_SELECT | BUTTON_DOWN)
#define SOKOBAN_LEVEL_REPEAT (BUTTON_SELECT | BUTTON_RIGHT)
#define SOKOBAN_LEVEL_UP (BUTTON_SELECT | BUTTON_UP)
#define SOKOBAN_PAUSE BUTTON_SELECT
#define BUTTON_SAVE BUTTON_SELECT
#define BUTTON_SAVE_NAME "SELECT"

#elif CONFIG_KEYPAD == SANSA_FUZE_PAD
#define SOKOBAN_LEFT        BUTTON_LEFT
#define SOKOBAN_RIGHT       BUTTON_RIGHT
#define SOKOBAN_UP          BUTTON_UP
#define SOKOBAN_DOWN        BUTTON_DOWN
#define SOKOBAN_MENU        (BUTTON_HOME|BUTTON_REPEAT)
#define SOKOBAN_UNDO_PRE    BUTTON_SELECT
#define SOKOBAN_UNDO       (BUTTON_SELECT | BUTTON_REL)
#define SOKOBAN_REDO       (BUTTON_SELECT | BUTTON_LEFT)
#define SOKOBAN_LEVEL_DOWN (BUTTON_SELECT | BUTTON_DOWN)
#define SOKOBAN_LEVEL_REPEAT (BUTTON_SELECT | BUTTON_RIGHT)
#define SOKOBAN_LEVEL_UP   (BUTTON_SELECT | BUTTON_UP)
#define SOKOBAN_PAUSE       BUTTON_SELECT
#define BUTTON_SAVE         BUTTON_SELECT
#define BUTTON_SAVE_NAME    "SELECT"

#elif CONFIG_KEYPAD == SANSA_C200_PAD
#define SOKOBAN_LEFT BUTTON_LEFT
#define SOKOBAN_RIGHT BUTTON_RIGHT
#define SOKOBAN_UP BUTTON_UP
#define SOKOBAN_DOWN BUTTON_DOWN
#define SOKOBAN_MENU BUTTON_POWER
#define SOKOBAN_UNDO_PRE BUTTON_SELECT
#define SOKOBAN_UNDO (BUTTON_SELECT | BUTTON_REL)
#define SOKOBAN_REDO BUTTON_REC
#define SOKOBAN_LEVEL_DOWN BUTTON_VOL_DOWN
#define SOKOBAN_LEVEL_REPEAT (BUTTON_SELECT | BUTTON_RIGHT)
#define SOKOBAN_LEVEL_UP BUTTON_VOL_UP
#define SOKOBAN_PAUSE BUTTON_SELECT
#define BUTTON_SAVE BUTTON_SELECT
#define BUTTON_SAVE_NAME "SELECT"

#elif CONFIG_KEYPAD == SANSA_CLIP_PAD
#define SOKOBAN_LEFT BUTTON_LEFT
#define SOKOBAN_RIGHT BUTTON_RIGHT
#define SOKOBAN_UP BUTTON_UP
#define SOKOBAN_DOWN BUTTON_DOWN
#define SOKOBAN_MENU BUTTON_POWER
#define SOKOBAN_UNDO_PRE BUTTON_SELECT
#define SOKOBAN_UNDO (BUTTON_SELECT | BUTTON_REL)
#define SOKOBAN_REDO BUTTON_HOME
#define SOKOBAN_LEVEL_DOWN BUTTON_VOL_DOWN
#define SOKOBAN_LEVEL_REPEAT (BUTTON_SELECT | BUTTON_RIGHT)
#define SOKOBAN_LEVEL_UP BUTTON_VOL_UP
#define SOKOBAN_PAUSE BUTTON_SELECT
#define BUTTON_SAVE BUTTON_SELECT
#define BUTTON_SAVE_NAME "SELECT"

#elif CONFIG_KEYPAD == SANSA_M200_PAD
#define SOKOBAN_LEFT BUTTON_LEFT
#define SOKOBAN_RIGHT BUTTON_RIGHT
#define SOKOBAN_UP BUTTON_UP
#define SOKOBAN_DOWN BUTTON_DOWN
#define SOKOBAN_MENU BUTTON_POWER
#define SOKOBAN_UNDO_PRE BUTTON_SELECT
#define SOKOBAN_UNDO (BUTTON_SELECT | BUTTON_REL)
#define SOKOBAN_REDO (BUTTON_SELECT | BUTTON_UP)
#define SOKOBAN_LEVEL_DOWN BUTTON_VOL_DOWN
#define SOKOBAN_LEVEL_REPEAT (BUTTON_SELECT | BUTTON_RIGHT)
#define SOKOBAN_LEVEL_UP BUTTON_VOL_UP
#define SOKOBAN_PAUSE BUTTON_SELECT
#define BUTTON_SAVE BUTTON_SELECT
#define BUTTON_SAVE_NAME "SELECT"

#elif CONFIG_KEYPAD == GIGABEAT_S_PAD
#define SOKOBAN_LEFT BUTTON_LEFT
#define SOKOBAN_RIGHT BUTTON_RIGHT
#define SOKOBAN_UP BUTTON_UP
#define SOKOBAN_DOWN BUTTON_DOWN
#define SOKOBAN_MENU BUTTON_MENU
#define SOKOBAN_UNDO BUTTON_VOL_UP
#define SOKOBAN_REDO BUTTON_VOL_DOWN
#define SOKOBAN_LEVEL_DOWN BUTTON_PREV
#define SOKOBAN_LEVEL_REPEAT BUTTON_PLAY
#define SOKOBAN_LEVEL_UP BUTTON_NEXT
#define SOKOBAN_PAUSE BUTTON_SELECT
#define BUTTON_SAVE BUTTON_SELECT
#define BUTTON_SAVE_NAME "SELECT"

#elif CONFIG_KEYPAD == MROBE100_PAD
#define SOKOBAN_LEFT BUTTON_LEFT
#define SOKOBAN_RIGHT BUTTON_RIGHT
#define SOKOBAN_UP BUTTON_UP
#define SOKOBAN_DOWN BUTTON_DOWN
#define SOKOBAN_MENU BUTTON_POWER
#define SOKOBAN_UNDO BUTTON_SELECT
#define SOKOBAN_REDO BUTTON_MENU
#define SOKOBAN_LEVEL_DOWN (BUTTON_DISPLAY | BUTTON_DOWN)
#define SOKOBAN_LEVEL_REPEAT (BUTTON_DISPLAY | BUTTON_RIGHT)
#define SOKOBAN_LEVEL_UP (BUTTON_DISPLAY | BUTTON_UP)
#define SOKOBAN_PAUSE BUTTON_SELECT
#define BUTTON_SAVE BUTTON_SELECT
#define BUTTON_SAVE_NAME "SELECT"

#elif CONFIG_KEYPAD == IAUDIO_M3_PAD
#define SOKOBAN_LEFT BUTTON_RC_REW
#define SOKOBAN_RIGHT BUTTON_RC_FF
#define SOKOBAN_UP BUTTON_RC_VOL_UP
#define SOKOBAN_DOWN BUTTON_RC_VOL_DOWN
#define SOKOBAN_MENU BUTTON_RC_REC
#define SOKOBAN_UNDO BUTTON_RC_MODE
#define SOKOBAN_REDO BUTTON_RC_MENU
#define SOKOBAN_PAUSE BUTTON_RC_PLAY
#define BUTTON_SAVE BUTTON_RC_PLAY
#define BUTTON_SAVE_NAME "PLAY"

#define SOKOBAN_RC_MENU BUTTON_REC

#elif CONFIG_KEYPAD == COWON_D2_PAD
#define SOKOBAN_MENU BUTTON_MENU
#define SOKOBAN_LEVEL_DOWN BUTTON_MINUS
#define SOKOBAN_LEVEL_UP BUTTON_PLUS
#define SOKOBAN_MENU_NAME "[MENU]"

#elif CONFIG_KEYPAD == CREATIVE_ZENXFI3_PAD
#define SOKOBAN_LEFT          BUTTON_BACK
#define SOKOBAN_RIGHT         BUTTON_MENU
#define SOKOBAN_UP            BUTTON_UP
#define SOKOBAN_DOWN          BUTTON_DOWN
#define SOKOBAN_MENU          BUTTON_POWER
#define SOKOBAN_UNDO         (BUTTON_PLAY | BUTTON_BACK)
#define SOKOBAN_REDO         (BUTTON_PLAY | BUTTON_MENU)
#define SOKOBAN_LEVEL_DOWN    BUTTON_VOL_DOWN
#define SOKOBAN_LEVEL_REPEAT (BUTTON_PLAY | BUTTON_POWER)
#define SOKOBAN_LEVEL_UP      BUTTON_VOL_UP
#define SOKOBAN_PAUSE         BUTTON_PLAY
#define BUTTON_SAVE           BUTTON_PLAY
#define BUTTON_SAVE_NAME     "PLAY"

#elif CONFIG_KEYPAD == SONY_NWZ_PAD
#define SOKOBAN_LEFT         BUTTON_LEFT
#define SOKOBAN_RIGHT        BUTTON_RIGHT
#define SOKOBAN_UP           BUTTON_UP
#define SOKOBAN_DOWN         BUTTON_DOWN
#define SOKOBAN_MENU         BUTTON_POWER
#define SOKOBAN_UNDO         BUTTON_BACK
#define SOKOBAN_REDO         BUTTON_NONE
#define SOKOBAN_PAUSE        BUTTON_PLAY
#define BUTTON_SAVE          BUTTON_PLAY
#define BUTTON_SAVE_NAME    "Play"

#elif CONFIG_KEYPAD == CREATIVE_ZEN_PAD
#define SOKOBAN_LEFT         BUTTON_LEFT
#define SOKOBAN_RIGHT        BUTTON_RIGHT
#define SOKOBAN_UP           BUTTON_UP
#define SOKOBAN_DOWN         BUTTON_DOWN
#define SOKOBAN_MENU         BUTTON_MENU
#define SOKOBAN_UNDO         BUTTON_BACK
#define SOKOBAN_REDO         BUTTON_SHORTCUT
#define SOKOBAN_PAUSE        BUTTON_PLAYPAUSE
#define BUTTON_SAVE          BUTTON_PLAYPAUSE
#define BUTTON_SAVE_NAME    "Play/pause"

#elif CONFIG_KEYPAD == AGPTEK_ROCKER_PAD
#define SOKOBAN_LEFT         BUTTON_LEFT
#define SOKOBAN_RIGHT        BUTTON_RIGHT
#define SOKOBAN_UP           BUTTON_UP
#define SOKOBAN_DOWN         BUTTON_DOWN
#define SOKOBAN_MENU         BUTTON_POWER
#define SOKOBAN_UNDO         BUTTON_VOLUP
#define SOKOBAN_REDO         BUTTON_VOLDOWN
#define SOKOBAN_PAUSE        BUTTON_SELECT
#define BUTTON_SAVE          BUTTON_SELECT
#define BUTTON_SAVE_NAME    "Select"

#elif CONFIG_KEYPAD == PHILIPS_HDD1630_PAD
#define SOKOBAN_LEFT BUTTON_LEFT
#define SOKOBAN_RIGHT BUTTON_RIGHT
#define SOKOBAN_UP BUTTON_UP
#define SOKOBAN_DOWN BUTTON_DOWN
#define SOKOBAN_MENU BUTTON_MENU
#define SOKOBAN_UNDO BUTTON_VIEW
#define SOKOBAN_REDO (BUTTON_SELECT | BUTTON_VIEW)
#define SOKOBAN_LEVEL_DOWN BUTTON_VOL_DOWN
#define SOKOBAN_LEVEL_REPEAT BUTTON_POWER
#define SOKOBAN_LEVEL_UP BUTTON_VOL_UP
#define SOKOBAN_PAUSE BUTTON_SELECT
#define BUTTON_SAVE BUTTON_PLAYLIST
#define BUTTON_SAVE_NAME "PLAYLIST"

#elif CONFIG_KEYPAD == PHILIPS_HDD6330_PAD
#define SOKOBAN_LEFT BUTTON_LEFT
#define SOKOBAN_RIGHT BUTTON_RIGHT
#define SOKOBAN_UP BUTTON_UP
#define SOKOBAN_DOWN BUTTON_DOWN
#define SOKOBAN_MENU BUTTON_MENU
#define SOKOBAN_UNDO BUTTON_PREV
#define SOKOBAN_REDO (BUTTON_PLAY | BUTTON_PREV)
#define SOKOBAN_LEVEL_DOWN BUTTON_VOL_DOWN
#define SOKOBAN_LEVEL_REPEAT BUTTON_POWER
#define SOKOBAN_LEVEL_UP BUTTON_VOL_UP
#define SOKOBAN_PAUSE BUTTON_PLAY
#define BUTTON_SAVE BUTTON_NEXT
#define BUTTON_SAVE_NAME "NEXT"

#elif CONFIG_KEYPAD == PHILIPS_SA9200_PAD
#define SOKOBAN_LEFT BUTTON_PREV
#define SOKOBAN_RIGHT BUTTON_NEXT
#define SOKOBAN_UP BUTTON_UP
#define SOKOBAN_DOWN BUTTON_DOWN
#define SOKOBAN_MENU BUTTON_MENU
#define SOKOBAN_UNDO BUTTON_LEFT
#define SOKOBAN_REDO (BUTTON_LEFT | BUTTON_PLAY)
#define SOKOBAN_LEVEL_DOWN BUTTON_VOL_DOWN
#define SOKOBAN_LEVEL_REPEAT BUTTON_POWER
#define SOKOBAN_LEVEL_UP BUTTON_VOL_UP
#define SOKOBAN_PAUSE BUTTON_PLAY
#define BUTTON_SAVE BUTTON_RIGHT
#define BUTTON_SAVE_NAME "RIGHT"

#elif CONFIG_KEYPAD == ONDAVX747_PAD || CONFIG_KEYPAD == TS28_PAD
#define SOKOBAN_MENU BUTTON_MENU
#define SOKOBAN_MENU_NAME "[MENU]"

#elif CONFIG_KEYPAD == ONDAVX777_PAD
#define SOKOBAN_MENU BUTTON_POWER
#define SOKOBAN_MENU_NAME "[POWER]"

#elif CONFIG_KEYPAD == MROBE500_PAD

#define SOKOBAN_MENU BUTTON_POWER
#define SOKOBAN_MENU_NAME "[POWER]"

#elif CONFIG_KEYPAD == SAMSUNG_YH820_PAD
#define SOKOBAN_LEFT         BUTTON_LEFT
#define SOKOBAN_RIGHT        BUTTON_RIGHT
#define SOKOBAN_UP           BUTTON_UP
#define SOKOBAN_DOWN         BUTTON_DOWN
#define SOKOBAN_MENU         BUTTON_PLAY
#define SOKOBAN_UNDO         BUTTON_REW
#define SOKOBAN_REDO         BUTTON_FFWD
#define SOKOBAN_LEVEL_DOWN   (BUTTON_REC | BUTTON_DOWN)
#define SOKOBAN_LEVEL_REPEAT (BUTTON_REC | BUTTON_RIGHT)
#define SOKOBAN_LEVEL_UP     (BUTTON_REC | BUTTON_UP)
#define SOKOBAN_QUIT_REPLAY  BUTTON_REW
#define SOKOBAN_PAUSE        BUTTON_PLAY
#define BUTTON_SAVE          BUTTON_PLAY
#define BUTTON_SAVE_NAME "PLAY"

#elif CONFIG_KEYPAD == SAMSUNG_YH92X_PAD
#define SOKOBAN_LEFT         BUTTON_LEFT
#define SOKOBAN_RIGHT        BUTTON_RIGHT
#define SOKOBAN_UP           BUTTON_UP
#define SOKOBAN_DOWN         BUTTON_DOWN
#define SOKOBAN_MENU_PRE     BUTTON_PLAY
#define SOKOBAN_MENU         (BUTTON_PLAY | BUTTON_REL)
#define SOKOBAN_UNDO         BUTTON_REW
#define SOKOBAN_REDO         BUTTON_FFWD
#define SOKOBAN_LEVEL_DOWN   (BUTTON_PLAY | BUTTON_DOWN)
#define SOKOBAN_LEVEL_REPEAT (BUTTON_PLAY | BUTTON_RIGHT)
#define SOKOBAN_LEVEL_UP     (BUTTON_PLAY | BUTTON_UP)
#define SOKOBAN_QUIT_REPLAY  BUTTON_REW
#define SOKOBAN_PAUSE        BUTTON_PLAY
#define BUTTON_SAVE          BUTTON_PLAY
#define BUTTON_SAVE_NAME "PLAY"

#elif CONFIG_KEYPAD == PBELL_VIBE500_PAD
#define SOKOBAN_LEFT         BUTTON_PREV
#define SOKOBAN_RIGHT        BUTTON_NEXT
#define SOKOBAN_UP           BUTTON_UP
#define SOKOBAN_DOWN         BUTTON_DOWN
#define SOKOBAN_MENU         BUTTON_REC
#define SOKOBAN_UNDO         BUTTON_CANCEL
#define SOKOBAN_REDO         BUTTON_OK
#define SOKOBAN_LEVEL_DOWN   (BUTTON_OK | BUTTON_PREV)
#define SOKOBAN_LEVEL_REPEAT (BUTTON_OK | BUTTON_CANCEL)
#define SOKOBAN_LEVEL_UP     (BUTTON_OK | BUTTON_NEXT)
#define SOKOBAN_PAUSE        BUTTON_PLAY
#define BUTTON_SAVE          BUTTON_MENU
#define BUTTON_SAVE_NAME "MENU"

#elif CONFIG_KEYPAD == MPIO_HD200_PAD
#define SOKOBAN_LEFT         BUTTON_VOL_DOWN
#define SOKOBAN_RIGHT        BUTTON_VOL_UP
#define SOKOBAN_UP           BUTTON_REW
#define SOKOBAN_DOWN         BUTTON_FF
#define SOKOBAN_MENU         BUTTON_FUNC
#define SOKOBAN_UNDO         (BUTTON_PLAY | BUTTON_REW)
#define SOKOBAN_REDO         (BUTTON_PLAY | BUTTON_FF)
#define SOKOBAN_LEVEL_DOWN   (BUTTON_PLAY | BUTTON_VOL_DOWN)
#define SOKOBAN_LEVEL_REPEAT BUTTON_REC
#define SOKOBAN_LEVEL_UP     (BUTTON_PLAY | BUTTON_VOL_UP)
#define SOKOBAN_PAUSE        BUTTON_PLAY
#define BUTTON_SAVE          (BUTTON_PLAY|BUTTON_FUNC)
#define BUTTON_SAVE_NAME "PLAY+FUNC"

#elif CONFIG_KEYPAD == MPIO_HD300_PAD
#define SOKOBAN_LEFT         BUTTON_REW
#define SOKOBAN_RIGHT        BUTTON_FF
#define SOKOBAN_UP           BUTTON_UP
#define SOKOBAN_DOWN         BUTTON_DOWN
#define SOKOBAN_MENU         (BUTTON_MENU | BUTTON_REPEAT)
#define SOKOBAN_UNDO         BUTTON_REC
#define SOKOBAN_REDO         BUTTON_PLAY
#define SOKOBAN_LEVEL_DOWN   (BUTTON_PLAY | BUTTON_REW)
#define SOKOBAN_LEVEL_REPEAT (BUTTON_PLAY | BUTTON_ENTER)
#define SOKOBAN_LEVEL_UP     (BUTTON_PLAY | BUTTON_FF)
#define SOKOBAN_PAUSE        BUTTON_PLAY
#define BUTTON_SAVE          (BUTTON_ENTER | BUTTON_REL)
#define BUTTON_SAVE_NAME "ENTER"

#elif CONFIG_KEYPAD == SANSA_FUZEPLUS_PAD
#define SOKOBAN_LEFT         BUTTON_LEFT
#define SOKOBAN_RIGHT        BUTTON_RIGHT
#define SOKOBAN_UP           BUTTON_UP
#define SOKOBAN_DOWN         BUTTON_DOWN
#define SOKOBAN_MENU         BUTTON_POWER
#define SOKOBAN_UNDO_PRE     BUTTON_BOTTOMLEFT
#define SOKOBAN_UNDO         (BUTTON_BOTTOMLEFT|BUTTON_REL)
#define SOKOBAN_REDO_PRE     BUTTON_BOTTOMRIGHT
#define SOKOBAN_REDO         (BUTTON_BOTTOMRIGHT|BUTTON_REL)
#define SOKOBAN_LEVEL_REPEAT BUTTON_BACK
#define SOKOBAN_LEVEL_DOWN   BUTTON_VOL_DOWN
#define SOKOBAN_LEVEL_UP     BUTTON_VOL_UP
#define SOKOBAN_PAUSE        BUTTON_PLAYPAUSE
#define BUTTON_SAVE          (BUTTON_SELECT|BUTTON_REPEAT)
#define BUTTON_SAVE_NAME     "SELECT LONG"

#elif CONFIG_KEYPAD == SANSA_CONNECT_PAD
#define SOKOBAN_LEFT         BUTTON_LEFT
#define SOKOBAN_RIGHT        BUTTON_RIGHT
#define SOKOBAN_UP           BUTTON_UP
#define SOKOBAN_DOWN         BUTTON_DOWN
#define SOKOBAN_MENU         BUTTON_POWER
#define SOKOBAN_UNDO         BUTTON_PREV
#define SOKOBAN_REDO         BUTTON_NEXT
#define SOKOBAN_LEVEL_DOWN   BUTTON_VOL_DOWN
#define SOKOBAN_LEVEL_REPEAT (BUTTON_NEXT|BUTTON_PREV)
#define SOKOBAN_LEVEL_UP     BUTTON_VOL_UP
#define SOKOBAN_PAUSE        BUTTON_SELECT
#define BUTTON_SAVE          (BUTTON_SELECT|BUTTON_REPEAT)
#define BUTTON_SAVE_NAME "SELECT LONG"

#elif CONFIG_KEYPAD == SAMSUNG_YPR0_PAD
#define SOKOBAN_LEFT BUTTON_LEFT
#define SOKOBAN_RIGHT BUTTON_RIGHT
#define SOKOBAN_UP BUTTON_UP
#define SOKOBAN_DOWN BUTTON_DOWN
#define SOKOBAN_MENU BUTTON_MENU
#define SOKOBAN_UNDO BUTTON_BACK
#define SOKOBAN_REDO BUTTON_USER
//#define SOKOBAN_LEVEL_DOWN (BUTTON_POWER|BUTTON_REL)
//#define SOKOBAN_LEVEL_REPEAT (BUTTON_CENTER|BUTTON_REPEAT)
//#define SOKOBAN_LEVEL_UP (BUTTON_MENU|BUTTON_REPEAT)
#define SOKOBAN_PAUSE BUTTON_SELECT
#define BUTTON_SAVE BUTTON_SELECT
#define BUTTON_SAVE_NAME "SELECT"

#elif CONFIG_KEYPAD == HM60X_PAD
#define SOKOBAN_LEFT  BUTTON_LEFT
#define SOKOBAN_RIGHT BUTTON_RIGHT
#define SOKOBAN_UP    BUTTON_UP
#define SOKOBAN_DOWN  BUTTON_DOWN
#define SOKOBAN_MENU  BUTTON_POWER
#define SOKOBAN_UNDO  BUTTON_SELECT
#define SOKOBAN_REDO  (BUTTON_SELECT|BUTTON_POWER)
#define SOKOBAN_LEVEL_DOWN (BUTTON_DOWN|BUTTON_POWER)
#define SOKOBAN_LEVEL_UP (BUTTON_UP | BUTTON_POWER)
#define SOKOBAN_PAUSE (BUTTON_RIGHT|BUTTON_POWER)
#define BUTTON_SAVE (BUTTON_LEFT|BUTTON_POWER)
#define BUTTON_SAVE_NAME "LEFT + POWER"

#elif CONFIG_KEYPAD == HM801_PAD
#define SOKOBAN_LEFT  BUTTON_LEFT
#define SOKOBAN_RIGHT BUTTON_RIGHT
#define SOKOBAN_UP    BUTTON_UP
#define SOKOBAN_DOWN  BUTTON_DOWN
#define SOKOBAN_MENU  BUTTON_POWER
#define SOKOBAN_UNDO  BUTTON_SELECT
#define SOKOBAN_REDO  (BUTTON_POWER | BUTTON_SELECT)
#define SOKOBAN_LEVEL_DOWN BUTTON_PREV
#define SOKOBAN_LEVEL_UP BUTTON_NEXT
#define SOKOBAN_PAUSE BUTTON_PLAY
#define BUTTON_SAVE (BUTTON_POWER | BUTTON_PLAY)
#define BUTTON_SAVE_NAME "POWER + PLAY"

#elif CONFIG_KEYPAD == DX50_PAD
#define SOKOBAN_MENU   (BUTTON_POWER|BUTTON_REL)
#define SOKOBAN_PAUSE  BUTTON_PLAY
#define SOKOBAN_LEVEL_DOWN BUTTON_LEFT
#define SOKOBAN_LEVEL_UP BUTTON_RIGHT
#define SOKOBAN_MENU_NAME "Power"
#define SOKOBAN_PAUSE_NAME "Play"

#elif CONFIG_KEYPAD == CREATIVE_ZENXFI2_PAD
#define SOKOBAN_MENU    BUTTON_MENU
#define SOKOBAN_MENU_NAME     "[MENU]"

#elif CONFIG_KEYPAD == XDUOO_X3_PAD
#define SOKOBAN_LEFT BUTTON_PREV
#define SOKOBAN_RIGHT BUTTON_NEXT
#define SOKOBAN_UP BUTTON_HOME
#define SOKOBAN_DOWN BUTTON_OPTION
#define SOKOBAN_MENU BUTTON_POWER
#define SOKOBAN_UNDO_PRE BUTTON_PLAY
#define SOKOBAN_UNDO (BUTTON_PLAY | BUTTON_REL)
#define SOKOBAN_REDO (BUTTON_PWRALT | BUTTON_PLAY)
#define SOKOBAN_LEVEL_DOWN BUTTON_VOL_DOWN
#define SOKOBAN_LEVEL_REPEAT (BUTTON_PLAY | BUTTON_NEXT)
#define SOKOBAN_LEVEL_UP BUTTON_VOL_UP
#define SOKOBAN_PAUSE BUTTON_PLAY
#define BUTTON_SAVE BUTTON_PLAY
#define BUTTON_SAVE_NAME "PLAY"

#elif CONFIG_KEYPAD == XDUOO_X3II_PAD || CONFIG_KEYPAD == XDUOO_X20_PAD
#define SOKOBAN_LEFT BUTTON_PREV
#define SOKOBAN_RIGHT BUTTON_NEXT
#define SOKOBAN_UP BUTTON_HOME
#define SOKOBAN_DOWN BUTTON_OPTION
#define SOKOBAN_MENU BUTTON_POWER
#define SOKOBAN_UNDO_PRE BUTTON_PLAY
#define SOKOBAN_UNDO (BUTTON_PLAY | BUTTON_REL)
#define SOKOBAN_REDO (BUTTON_POWER | BUTTON_PLAY)
#define SOKOBAN_LEVEL_DOWN BUTTON_VOL_DOWN
#define SOKOBAN_LEVEL_REPEAT (BUTTON_PLAY | BUTTON_NEXT)
#define SOKOBAN_LEVEL_UP BUTTON_VOL_UP
#define SOKOBAN_PAUSE BUTTON_PLAY
#define BUTTON_SAVE BUTTON_PLAY
#define BUTTON_SAVE_NAME "PLAY"

#elif CONFIG_KEYPAD == IHIFI_770_PAD || CONFIG_KEYPAD == IHIFI_800_PAD
#define SOKOBAN_LEFT BUTTON_HOME
#define SOKOBAN_RIGHT BUTTON_VOL_DOWN
#define SOKOBAN_UP BUTTON_PREV
#define SOKOBAN_DOWN BUTTON_NEXT
#define SOKOBAN_MENU BUTTON_POWER
#define SOKOBAN_UNDO_PRE BUTTON_PLAY
#define SOKOBAN_UNDO (BUTTON_PLAY | BUTTON_REL)
#define SOKOBAN_REDO (BUTTON_POWER | BUTTON_PLAY)
#define SOKOBAN_LEVEL_DOWN (BUTTON_POWER | BUTTON_VOL_DOWN)
#define SOKOBAN_LEVEL_REPEAT (BUTTON_POWER | BUTTON_HOME)
#define SOKOBAN_LEVEL_UP (BUTTON_POWER | BUTTON_VOL_UP)
#define SOKOBAN_PAUSE BUTTON_PLAY
#define BUTTON_SAVE BUTTON_PLAY
#define BUTTON_SAVE_NAME "PLAY"

#elif CONFIG_KEYPAD == EROSQ_PAD
#define SOKOBAN_LEFT BUTTON_SCROLL_BACK
#define SOKOBAN_RIGHT BUTTON_SCROLL_FWD
#define SOKOBAN_UP BUTTON_PREV
#define SOKOBAN_DOWN BUTTON_NEXT
#define SOKOBAN_MENU BUTTON_MENU
#define SOKOBAN_UNDO_PRE BUTTON_PLAY
#define SOKOBAN_UNDO (BUTTON_PLAY | BUTTON_REL)
#define SOKOBAN_REDO (BUTTON_POWER | BUTTON_PLAY)
#define SOKOBAN_LEVEL_DOWN BUTTON_VOL_DOWN
#define SOKOBAN_LEVEL_REPEAT BUTTON_BACK
#define SOKOBAN_LEVEL_UP BUTTON_VOL_UP
#define SOKOBAN_PAUSE BUTTON_PLAY
#define BUTTON_SAVE BUTTON_PLAY
#define BUTTON_SAVE_NAME "PLAY"

#elif CONFIG_KEYPAD == FIIO_M3K_PAD
#define SOKOBAN_LEFT        BUTTON_LEFT
#define SOKOBAN_RIGHT       BUTTON_RIGHT
#define SOKOBAN_UP          BUTTON_UP
#define SOKOBAN_DOWN        BUTTON_DOWN
#define SOKOBAN_MENU        BUTTON_MENU
#define SOKOBAN_UNDO        BUTTON_VOL_DOWN
#define SOKOBAN_REDO        BUTTON_VOL_UP
#define SOKOBAN_LEVEL_DOWN   (BUTTON_PLAY|BUTTON_VOL_DOWN)
#define SOKOBAN_LEVEL_UP     (BUTTON_PLAY|BUTTON_VOL_UP)
#define SOKOBAN_LEVEL_REPEAT (BUTTON_PLAY|BUTTON_POWER)
#define SOKOBAN_PAUSE       BUTTON_SELECT
#define BUTTON_SAVE        BUTTON_BACK
#define BUTTON_SAVE_NAME   "BACK"

#elif CONFIG_KEYPAD == SHANLING_Q1_PAD || CONFIG_KEYPAD == HIBY_R3PROII_PAD || CONFIG_KEYPAD == HIDIZS_AP80MAX_PAD
/* use touchscreen */

#elif CONFIG_KEYPAD == MA_PAD
#define SOKOBAN_LEFT        BUTTON_LEFT
#define SOKOBAN_RIGHT       BUTTON_RIGHT
#define SOKOBAN_UP          BUTTON_UP
#define SOKOBAN_DOWN        BUTTON_DOWN
#define SOKOBAN_MENU        BUTTON_MENU
#define SOKOBAN_UNDO        (BUTTON_PLAY|BUTTON_BACK)
#define SOKOBAN_REDO        BUTTON_PLAY
//#define SOKOBAN_LEVEL_DOWN   (BUTTON_PLAY|BUTTON_VOL_DOWN)
//#define SOKOBAN_LEVEL_UP     (BUTTON_PLAY|BUTTON_VOL_UP)
//#define SOKOBAN_LEVEL_REPEAT (BUTTON_PLAY|BUTTON_POWER)
#define SOKOBAN_PAUSE      BUTTON_BACK
#define BUTTON_SAVE        (BUTTON_MENU|BUTTON_BACK)
#define BUTTON_SAVE_NAME   "BACK"

#elif CONFIG_KEYPAD == RG_NANO_PAD
#define SOKOBAN_LEFT         BUTTON_LEFT
#define SOKOBAN_RIGHT        BUTTON_RIGHT
#define SOKOBAN_UP           BUTTON_UP
#define SOKOBAN_DOWN         BUTTON_DOWN
#define SOKOBAN_MENU         BUTTON_START
#define SOKOBAN_UNDO         BUTTON_B
#define SOKOBAN_REDO         BUTTON_Y
#define SOKOBAN_LEVEL_REPEAT BUTTON_R
#define SOKOBAN_QUIT_REPLAY  BUTTON_X
#define SOKOBAN_PAUSE        BUTTON_L
#define BUTTON_SAVE          BUTTON_A
#define BUTTON_SAVE_NAME    "A"

#elif CONFIG_KEYPAD == N3DS_PAD
#define SOKOBAN_LEFT       BUTTON_LEFT
#define SOKOBAN_RIGHT      BUTTON_RIGHT
#define SOKOBAN_UP         BUTTON_UP
#define SOKOBAN_DOWN       BUTTON_DOWN
#define SOKOBAN_MENU       BUTTON_MENU
#define SOKOBAN_UNDO       BUTTON_BACK
#define SOKOBAN_REDO       BUTTON_USER
//#define SOKOBAN_LEVEL_DOWN (BUTTON_POWER|BUTTON_REL)
//#define SOKOBAN_LEVEL_REPEAT (BUTTON_CENTER|BUTTON_REPEAT)
//#define SOKOBAN_LEVEL_UP (BUTTON_MENU|BUTTON_REPEAT)
#define SOKOBAN_PAUSE      BUTTON_SELECT
#define BUTTON_SAVE        BUTTON_SELECT

#define SOKOBAN_MENU_NAME     "X [TOPLEFT]"
#define SOKOBAN_UNDO_NAME     "B [BOTTOMRIGHT]"
#define SOKOBAN_REDO_NAME     "Y [BOTTOMLEFT]"
#define SOKOBAN_PAUSE_NAME    "A [CENTER]"
#define SOKOBAN_LEVEL_REPEAT_NAME "[TOPRIGHT]"
#define BUTTON_SAVE_NAME      "A [CENTER]"

#elif CONFIG_KEYPAD == ECHO_R1_PAD
#define SOKOBAN_LEFT         BUTTON_LEFT
#define SOKOBAN_RIGHT        BUTTON_RIGHT
#define SOKOBAN_UP           BUTTON_UP
#define SOKOBAN_DOWN         BUTTON_DOWN
#define SOKOBAN_MENU         BUTTON_POWER
#define SOKOBAN_UNDO         BUTTON_X
#define SOKOBAN_REDO         BUTTON_Y
#define SOKOBAN_LEVEL_REPEAT BUTTON_SELECT
#define SOKOBAN_PAUSE        BUTTON_START
#define BUTTON_SAVE          BUTTON_A
#define BUTTON_SAVE_NAME     "A"

#elif CONFIG_KEYPAD == YP3_PAD
#define SOKOBAN_LEFT          BUTTON_LEFT
#define SOKOBAN_RIGHT         BUTTON_RIGHT
#define SOKOBAN_UP            BUTTON_UP
#define SOKOBAN_DOWN          BUTTON_DOWN
#define SOKOBAN_MENU          (BUTTON_SELECT | BUTTON_REPEAT)
#define SOKOBAN_MENU_PRE      BUTTON_SELECT
#ifdef HAVE_GAME_KEYS
#define SOKOBAN_MENU_NAME     "Hold CENTER"
#define SOKOBAN_UNDO_NAME     "CENTER"
#else
#define SOKOBAN_MENU_NAME     "Long SELECT"
#define SOKOBAN_UNDO_NAME     "SELECT release"
#endif
#define SOKOBAN_UNDO          (BUTTON_SELECT | BUTTON_REL)
#define SOKOBAN_UNDO_PRE      BUTTON_SELECT
#ifdef TS17_LARK
/* The TS17's ring and centre share one ladder, so no ring chord can be
 * pressed there: vol+ (which can be held with a ring key) takes SELECT's
 * place in chords and a tap of on/off pauses. */
#define SOKOBAN_REDO          (BUTTON_VOL_UP | BUTTON_LEFT)
#define SOKOBAN_REDO_NAME     "VOL+LEFT"
#define SOKOBAN_LEVEL_REPEAT  (BUTTON_VOL_UP | BUTTON_RIGHT)
#define SOKOBAN_LEVEL_REPEAT_NAME "VOL+RIGHT"
#define SOKOBAN_PAUSE         BUTTON_POWER
#define SOKOBAN_PAUSE_NAME    "ON/OFF"
#define BUTTON_SAVE           (BUTTON_VOL_UP | BUTTON_DOWN)
#define BUTTON_SAVE_NAME      "VOL+DOWN"
#elif defined(HAVE_GAME_KEYS)   /* Menu is A, Back is B */
#define SOKOBAN_REDO          BUTTON_PAD_A
#define SOKOBAN_REDO_NAME     "MENU"
#define SOKOBAN_LEVEL_REPEAT_NAME "BACK"
#define SOKOBAN_PAUSE         BUTTON_SELECT
#define SOKOBAN_PAUSE_NAME    "MENU"
#define BUTTON_SAVE           BUTTON_PAD_A
#define BUTTON_SAVE_NAME      "MENU"
#else
#define SOKOBAN_REDO          (BUTTON_SELECT | BUTTON_LEFT)
#define SOKOBAN_REDO_NAME     "SELECT+LEFT"
#define SOKOBAN_LEVEL_REPEAT  (BUTTON_SELECT | BUTTON_RIGHT)
#define SOKOBAN_LEVEL_REPEAT_NAME "SELECT+RIGHT"
#define SOKOBAN_PAUSE         (BUTTON_SELECT | BUTTON_UP)
#define SOKOBAN_PAUSE_NAME    "SELECT+UP"
#define BUTTON_SAVE           (BUTTON_SELECT | BUTTON_DOWN)
#define BUTTON_SAVE_NAME      "SELECT+DOWN"
#endif

#elif CONFIG_KEYPAD == PSP_PAD
#define SOKOBAN_LEFT       BUTTON_LEFT
#define SOKOBAN_RIGHT      BUTTON_RIGHT
#define SOKOBAN_UP         BUTTON_UP
#define SOKOBAN_DOWN       BUTTON_DOWN
#define SOKOBAN_MENU       BUTTON_MENU
#define SOKOBAN_UNDO       BUTTON_BACK
#define SOKOBAN_REDO       BUTTON_USER
//#define SOKOBAN_LEVEL_DOWN (BUTTON_POWER|BUTTON_REL)
//#define SOKOBAN_LEVEL_REPEAT (BUTTON_CENTER|BUTTON_REPEAT)
//#define SOKOBAN_LEVEL_UP (BUTTON_MENU|BUTTON_REPEAT)
#define SOKOBAN_PAUSE      BUTTON_SELECT
#define BUTTON_SAVE        BUTTON_SELECT

#define SOKOBAN_MENU_NAME     "Triangle"
#define SOKOBAN_UNDO_NAME     "Circle"
#define SOKOBAN_REDO_NAME     "Square"
#define SOKOBAN_PAUSE_NAME    "Cross"
#define SOKOBAN_LEVEL_REPEAT_NAME ""
#define BUTTON_SAVE_NAME      "Cross"


#else
#error No keymap defined!
#endif

#ifdef HAVE_TOUCHSCREEN
#ifndef SOKOBAN_LEFT
#define SOKOBAN_LEFT          BUTTON_MIDLEFT
#endif
#ifndef SOKOBAN_RIGHT
#define SOKOBAN_RIGHT         BUTTON_MIDRIGHT
#endif
#ifndef SOKOBAN_UP
#define SOKOBAN_UP            BUTTON_TOPMIDDLE
#endif
#ifndef SOKOBAN_DOWN
#define SOKOBAN_DOWN          BUTTON_BOTTOMMIDDLE
#endif
#ifndef SOKOBAN_MENU
#define SOKOBAN_MENU          BUTTON_TOPLEFT
#define SOKOBAN_MENU_NAME     "[TOPLEFT]"
#endif
#ifndef SOKOBAN_UNDO
#define SOKOBAN_UNDO          BUTTON_BOTTOMRIGHT
#define SOKOBAN_UNDO_NAME     "[BOTTOMRIGHT]"
#endif
#ifndef SOKOBAN_REDO
#define SOKOBAN_REDO          BUTTON_BOTTOMLEFT
#define SOKOBAN_REDO_NAME     "[BOTTOMLEFT]"
#endif
#ifndef SOKOBAN_PAUSE
#define SOKOBAN_PAUSE         BUTTON_CENTER
#define SOKOBAN_PAUSE_NAME    "[CENTER]"
#endif
#ifndef SOKOBAN_LEVEL_REPEAT
#define SOKOBAN_LEVEL_REPEAT  BUTTON_TOPRIGHT
#define SOKOBAN_LEVEL_REPEAT_NAME "[TOPRIGHT]"
#endif
#ifndef BUTTON_SAVE
#define BUTTON_SAVE           BUTTON_CENTER
#define BUTTON_SAVE_NAME      "CENTER"
#endif
#endif

#ifndef SOKOBAN_QUIT_REPLAY
#define SOKOBAN_QUIT_REPLAY   SOKOBAN_MENU
#endif

#define SOKOBAN_FONT FONT_SYSFIXED
#endif /* !NATIVE_TOUCH */


/* The Location, Undo and LevelInfo structs are OO-flavored.
 * (oooh!-flavored as Schnueff puts it.)  It makes more you have to know,
 * but the overall data layout becomes more manageable. */

/* Level data & stats */
struct LevelInfo {
    int index;               /* Level index (level number - 1) */
    int moves;               /* Moves & pushes for the stats */
    int pushes;
    short boxes_to_go;       /* Number of unplaced boxes remaining in level */
    short height;            /* Height & width for centering level display */
    short width;
};

struct Location {
    short row;
    short col;
};

/* Our full undo history */
static struct UndoInfo {
    int count;               /* How many undos have been done */
    int current;             /* Which history is the current undo */
    int max;                 /* Which history is the max redoable */
    char history[MAX_UNDOS];
} undo_info;

/* Our playing board */
static struct BoardInfo {
    char board[ROWS][COLS];  /* The current board data */
    struct LevelInfo level;  /* Level data & stats */
    struct Location player;  /* Where the player is */
    int max_level;           /* The number of levels we have */
} current_info;

static struct BufferedBoards {
    char filename[MAX_PATH];   /* Filename of the levelset we're using */
    char data[MAX_LEVEL_DATA]; /* Buffered level data */
    int index[MAX_LEVELS + 1]; /* Where each buffered board begins & ends */
    int start;                 /* Index of first buffered board */
    int end;                   /* Index of last buffered board */
    short prebuffered_boards;  /* Number of boards before current to store */
} buffered_boards;


static char buf[ROWS*(COLS + 1)]; /* Enough for a whole board or a filename */


#ifdef NATIVE_TOUCH
static bool ui_is_running;
#endif

/* `format` may have a %s for the name */
static void show_error(const char *format, const char *name)
{
#ifdef NATIVE_TOUCH
    if (ui_is_running) {
        char text[128];
        rb->snprintf(text, sizeof(text), format, name);
        ui_toast(text);
        return;
    }
#endif
    rb->splashf(HZ*2, format, name);
}

static void init_undo(void)
{
    undo_info.count = 0;
    undo_info.current = 0;
    undo_info.max = 0;
}

static void get_delta(char direction, short *d_r, short *d_c)
{
    switch (direction) {
        case SOKOBAN_PUSH_LEFT:
        case SOKOBAN_MOVE_LEFT:
            *d_r = 0;
            *d_c = -1;
            break;
        case SOKOBAN_PUSH_RIGHT:
        case SOKOBAN_MOVE_RIGHT:
            *d_r = 0;
            *d_c = 1;
            break;
        case SOKOBAN_PUSH_UP:
        case SOKOBAN_MOVE_UP:
            *d_r = -1;
            *d_c = 0;
            break;
        case SOKOBAN_PUSH_DOWN:
        case SOKOBAN_MOVE_DOWN:
            *d_r = 1;
            *d_c = 0;
    }
}

static bool undo(void)
{
    char undo;
    short r, c;
    short d_r = 0, d_c = 0; /* delta row & delta col */
    char *space_cur, *space_next, *space_prev;
    bool undo_push = false;

    /* If no more undos or we've wrapped all the way around, quit */
    if (undo_info.count == 0 || undo_info.current - 1 == undo_info.max)
        return false;

    /* Move to previous undo in the list */
    if (undo_info.current == 0 && undo_info.count > 1)
        undo_info.current = MAX_UNDOS - 1;
    else
        undo_info.current--;

    undo_info.count--;

    undo = undo_info.history[undo_info.current];

    if (undo < SOKOBAN_MOVE_MIN)
        undo_push = true;

    get_delta(undo, &d_r, &d_c);

    r = current_info.player.row;
    c = current_info.player.col;

    /* Give the 3 spaces we're going to use better names */
    space_cur = &current_info.board[r][c];
    space_next = &current_info.board[r + d_r][c + d_c];
    space_prev = &current_info.board[r - d_r][c - d_c];

    /* Update board info */
    if (undo_push) {
        /* Moving box from goal to floor */
        if (*space_next == '*' && *space_cur == '@')
            current_info.level.boxes_to_go++;
        /* Moving box from floor to goal */
        else if (*space_next == '$' && *space_cur == '+')
            current_info.level.boxes_to_go--;

        /* Move box off of next space... */
        *space_next = (*space_next == '*' ? '.' : ' ');
        /* ...and on to current space */
        *space_cur = (*space_cur == '+' ? '*' : '$');

        current_info.level.pushes--;
    } else
        /* Just move player off of current space */
        *space_cur = (*space_cur == '+' ? '.' : ' ');
    /* Move player back to previous space */
    *space_prev = (*space_prev == '.' ? '+' : '@');

    /* Update position */
    current_info.player.row -= d_r;
    current_info.player.col -= d_c;

    current_info.level.moves--;

    return true;
}

static void add_undo(char undo)
{
    undo_info.history[undo_info.current] = undo;

    /* Wrap around if MAX_UNDOS exceeded */
    if (undo_info.current < (MAX_UNDOS - 1))
        undo_info.current++;
    else
        undo_info.current = 0;

    if (undo_info.count < MAX_UNDOS)
        undo_info.count++;
}

static bool move(char direction, bool redo)
{
    short r, c;
    short d_r = 0, d_c = 0; /* delta row & delta col */
    char *space_cur, *space_next, *space_beyond;
    bool push = false;

    get_delta(direction, &d_r, &d_c);

    r = current_info.player.row;
    c = current_info.player.col;

    /* Check for out-of-bounds */
    if (r + 2*d_r < 0 || r + 2*d_r >= ROWS ||
        c + 2*d_c < 0 || c + 2*d_c >= COLS)
        return false;

    /* Give the 3 spaces we're going to use better names */
    space_cur = &current_info.board[r][c];
    space_next = &current_info.board[r + d_r][c + d_c];
    space_beyond = &current_info.board[r + 2*d_r][c + 2*d_c];

    if (*space_next == '$' || *space_next == '*') {
        /* Change direction from move to push for undo */
        if (direction >= SOKOBAN_MOVE_MIN)
            direction -= SOKOBAN_MOVE_DIFF;
        push = true;
    }
    else if (direction < SOKOBAN_MOVE_MIN)
        /* Change back to move if redo/solution playback push is invalid */
        direction += SOKOBAN_MOVE_DIFF;

    /* Update board info */
    if (push) {
        /* Moving box from goal to floor */
        if (*space_next == '*' && *space_beyond == ' ')
            current_info.level.boxes_to_go++;
        /* Moving box from floor to goal */
        else if (*space_next == '$' && *space_beyond == '.')
            current_info.level.boxes_to_go--;
        /* Check for invalid move */
        else if (*space_beyond != '.' && *space_beyond != ' ')
            return false;

        /* Move player onto next space */
        *space_next = (*space_next == '*' ? '+' : '@');
        /* Move box onto space beyond next */
        *space_beyond = (*space_beyond == '.' ? '*' : '$');

        current_info.level.pushes++;
    } else {
        /* Check for invalid move */
        if (*space_next != '.' && *space_next != ' ')
            return false;

        /* Move player onto next space */
        *space_next = (*space_next == '.' ? '+' : '@');
    }
    /* Move player off of current space */
    *space_cur = (*space_cur == '+' ? '.' : ' ');

    /* Update position */
    current_info.player.row += d_r;
    current_info.player.col += d_c;

    current_info.level.moves++;

    /* Update undo_info.max to current on every normal move,
     * except if it's the same as a redo. */
        /* normal move and either */
    if (!redo &&
          /* moves have been undone... */
        ((undo_info.max != undo_info.current &&
          /* ...and the current move is NOT the same as the one in history */
          undo_info.history[undo_info.current] != direction) ||
         /* or moves have not been undone */
         undo_info.max == undo_info.current)) {
        add_undo(direction);
        undo_info.max = undo_info.current;
    } else /* redo move or move was same as redo */
        add_undo(direction); /* add_undo to update current */

    return true;
}

#if defined(SOKOBAN_REDO) || defined(NATIVE_TOUCH)
static bool redo(void)
{
    /* If no moves have been undone, quit */
    if (undo_info.current == undo_info.max)
        return false;

    return move(undo_info.history[(undo_info.current < MAX_UNDOS ?
                                   undo_info.current : 0)], true);
}
#endif

static void init_boards(void)
{
    rb->strlcpy(buffered_boards.filename, SOKOBAN_LEVELS_FILE,
                sizeof(buffered_boards.filename));

    current_info.level.index = 0;
    current_info.player.row = 0;
    current_info.player.col = 0;
    current_info.max_level = 0;

    buffered_boards.start = 0;
    buffered_boards.end = 0;
    buffered_boards.prebuffered_boards = 0;

    init_undo();
}

static bool read_levels(bool initialize)
{
    int fd = 0;
    short len;
    short lastlen = 0;
    short row = 0;
    int level_count = 0;

    int i = 0;
    int level_len = 0;
    bool index_set = false;

    /* Get the index of the first level to buffer */
    if (current_info.level.index > buffered_boards.prebuffered_boards &&
        !initialize)
        buffered_boards.start = current_info.level.index -
                                buffered_boards.prebuffered_boards;
    else
        buffered_boards.start = 0;

    if ((fd = rb->open(buffered_boards.filename, O_RDONLY)) < 0) {
        show_error(TEXT(SOKOBAN_CANT_OPEN, "Unable to open %s"),
                   buffered_boards.filename);
        return false;
    }

    do {
        len = rb->read_line(fd, buf, sizeof(buf));

        /* Correct len when trailing \r's or \n's are counted */
        if (len > 2 && buf[len - 2] == '\0')
            len -= 2;
        else if (len > 1 && buf[len - 1] == '\0')
            len--;

        /* Skip short lines & lines with non-level data */
        if (len >= 3 && ((buf[0] >= '1' && buf[0] <= '9') || buf[0] == '#' ||
            buf[0] == ' ' || buf[0] == '-' || buf[0] == '_')) {
            if (level_count >= buffered_boards.start) {
                /* Set the index of this level */
                if (!index_set &&
                    level_count - buffered_boards.start < MAX_LEVELS) {
                    buffered_boards.index[level_count - buffered_boards.start]
                                                                           = i;
                    index_set = true;
                }
                /* Copy buffer to board data */
                if (i + level_len + len < MAX_LEVEL_DATA) {
                    rb->memcpy(&buffered_boards.data[i + level_len], buf, len);
                    buffered_boards.data[i + level_len + len] = '\n';
                }
            }
            level_len += len + 1;
            row++;

        /* If newline & level is tall enough or is RLE */
        } else if (buf[0] == '\0' && (row > 2 || lastlen > 22)) {
            level_count++;
            if (level_count >= buffered_boards.start) {
                i += level_len;
                if (i < MAX_LEVEL_DATA)
                    buffered_boards.end = level_count;
                else if (!initialize)
                    break;
            }
            row = 0;
            level_len = 0;
            index_set = false;

        } else if (len > 22)
            len = 1;

#ifdef HAVE_PLUGIN_REPAIRS
    } while ((lastlen = len) > 0);      /* -1: a folder, or it can't be read */
#else
    } while ((lastlen = len));
#endif

    /* Set the index of the end of the last level */
    if (level_count - buffered_boards.start < MAX_LEVELS)
        buffered_boards.index[level_count - buffered_boards.start] = i;

    if (initialize) {
        current_info.max_level = level_count;
        buffered_boards.prebuffered_boards = buffered_boards.end/2;
    }

    rb->close(fd);

    return true;
}

static void load_level(void)
{
    int c, r;
    int i, n;
    int level_size;
    int index = current_info.level.index - buffered_boards.start;
    char *level;

    /* Get the buffered board index of the current level */
    if (current_info.level.index < buffered_boards.start ||
        current_info.level.index >= buffered_boards.end) {
        read_levels(false);
        if (current_info.level.index > buffered_boards.prebuffered_boards)
            index = buffered_boards.prebuffered_boards;
        else
            index = current_info.level.index;
    }
    level = &buffered_boards.data[buffered_boards.index[index]];

    /* Reset level info */
    current_info.level.moves = 0;
    current_info.level.pushes = 0;
    current_info.level.boxes_to_go = 0;
    current_info.level.width = 0;

    /* Clear board */
    for (r = 0; r < ROWS; r++)
        for (c = 0; c < COLS; c++)
            current_info.board[r][c] = 'X';

    level_size = buffered_boards.index[index + 1] -
                 buffered_boards.index[index];

    for (r = 0, c = 0, n = 1, i = 0; i < level_size; i++) {
        if (level[i] == '\n' || level[i] == '|') {
            if (c > 3) {
                /* Update max width of level & go to next row */
                if (c > current_info.level.width)
                    current_info.level.width = c;
                c = 0;
                r++;
                if (r >= ROWS)
                    break;
            }
        } else if (c < COLS) {
            /* Read RLE character's length into n */
            if (level[i] >= '0' && level[i] <= '9') {
                n = level[i++] - '0';
                if (level[i] >= '0' && level[i] <= '9')
                    n = n*10 + level[i++] - '0';
            }

            /* Cleanup & replace */
            if (level[i] == '%')
                level[i] = '*';
            else if (level[i] == '-' || level[i] == '_')
                level[i] = ' ';

            if (n > 1) {
                if (c + n >= COLS)
                    n = COLS - c;

                if (level[i] == '.')
                    current_info.level.boxes_to_go += n;

                /* Put RLE character n times */
                while (n--)
                    current_info.board[r][c++] = level[i];
                n = 1;

            } else {
                if (level[i] == '.' || level[i] == '+')
                    current_info.level.boxes_to_go++;

                if (level[i] == '@' ||level[i] == '+') {
                    current_info.player.row = r;
                    current_info.player.col = c;
                }

                current_info.board[r][c++] = level[i];
            }
        }
    }

    current_info.level.height = r;

#if LCD_DEPTH > 2
    /* Fill in blank space outside level on color targets */
    for (r = 0; r < ROWS; r++)
        for (c = 0; current_info.board[r][c] == ' ' && c < COLS; c++)
            current_info.board[r][c] = 'X';

    for (c = 0; c < COLS; c++) {
        for (r = 0; (current_info.board[r][c] == ' ' ||
             current_info.board[r][c] == 'X') && r < ROWS; r++)
            current_info.board[r][c] = 'X';
        for (r = ROWS - 1; (current_info.board[r][c] == ' ' ||
             current_info.board[r][c] == 'X') && r >= 0; r--)
            current_info.board[r][c] = 'X';
    }
#endif
}

#ifndef NATIVE_TOUCH
static void update_screen(void)
{
    int c, r;
    int rows, cols;

#if LCD_WIDTH - (COLS*SOKOBAN_TILESIZE) < 32
#define STAT_HEIGHT 25
#define STAT_X (LCD_WIDTH - 120)/2
#define STAT_Y (LCD_HEIGHT - STAT_HEIGHT)
#define BOARD_WIDTH LCD_WIDTH
#define BOARD_HEIGHT (LCD_HEIGHT - STAT_HEIGHT)
    rb->lcd_putsxy(STAT_X + 4, STAT_Y + 4, "Level");
    rb->lcd_putsxyf(STAT_X + 7, STAT_Y + 14, "%d", current_info.level.index + 1);
    rb->lcd_putsxy(STAT_X + 41, STAT_Y + 4, "Moves");
    rb->lcd_putsxyf(STAT_X + 44, STAT_Y + 14, "%d", current_info.level.moves);
    rb->lcd_putsxy(STAT_X + 79, STAT_Y + 4, "Pushes");
    rb->lcd_putsxyf(STAT_X + 82, STAT_Y + 14, "%d", current_info.level.pushes);

    rb->lcd_drawrect(STAT_X, STAT_Y, 38, STAT_HEIGHT);
    rb->lcd_drawrect(STAT_X + 37, STAT_Y, 39, STAT_HEIGHT);
    rb->lcd_drawrect(STAT_X + 75, STAT_Y, 45, STAT_HEIGHT);
#else
#if LCD_WIDTH - (COLS*SOKOBAN_TILESIZE) > 40
#define STAT_X (LCD_WIDTH - 40)
#else
#define STAT_X COLS*SOKOBAN_TILESIZE
#endif
#define STAT_Y (LCD_HEIGHT - 64)/2
#define STAT_WIDTH (LCD_WIDTH - STAT_X)
#define BOARD_WIDTH (LCD_WIDTH - STAT_WIDTH)
#define BOARD_HEIGHT LCD_HEIGHT
    rb->lcd_putsxy(STAT_X + 1, STAT_Y + 2, "Level");
    rb->lcd_putsxyf(STAT_X + 4, STAT_Y + 12, "%d", current_info.level.index + 1);
    rb->lcd_putsxy(STAT_X + 1, STAT_Y + 23, "Moves");
    rb->lcd_putsxyf(STAT_X + 4, STAT_Y + 33, "%d", current_info.level.moves);
#if STAT_WIDTH < 38
    rb->lcd_putsxy(STAT_X + 1, STAT_Y + 44, "Push");
#else
    rb->lcd_putsxy(STAT_X + 1, STAT_Y + 44, "Pushes");
#endif
    rb->lcd_putsxyf(STAT_X + 4, STAT_Y + 54, "%d", current_info.level.pushes);

    rb->lcd_drawrect(STAT_X, STAT_Y + 0, STAT_WIDTH, 64);
    rb->lcd_hline(STAT_X, LCD_WIDTH - 1, STAT_Y + 21);
    rb->lcd_hline(STAT_X, LCD_WIDTH - 1, STAT_Y + 42);

#endif

    /* load the board to the screen */
    for (rows = 0; rows < ROWS; rows++) {
        for (cols = 0; cols < COLS; cols++) {
            c = cols*SOKOBAN_TILESIZE +
                (BOARD_WIDTH - current_info.level.width*SOKOBAN_TILESIZE)/2;
            r = rows*SOKOBAN_TILESIZE +
                (BOARD_HEIGHT - current_info.level.height*SOKOBAN_TILESIZE)/2;

            switch(current_info.board[rows][cols]) {
                case 'X': /* blank space outside of level */
                    break;

                case ' ': /* floor */
                    rb->lcd_bitmap_part(sokoban_tiles, 0, 0*SOKOBAN_TILESIZE,
                        STRIDE( SCREEN_MAIN,
                                BMPWIDTH_sokoban_tiles,
                                BMPHEIGHT_sokoban_tiles),
                        c, r, SOKOBAN_TILESIZE, SOKOBAN_TILESIZE);
                    break;

                case '#': /* wall */
                    rb->lcd_bitmap_part(sokoban_tiles, 0, 1*SOKOBAN_TILESIZE,
                        STRIDE( SCREEN_MAIN,
                                BMPWIDTH_sokoban_tiles,
                                BMPHEIGHT_sokoban_tiles),
                        c, r, SOKOBAN_TILESIZE, SOKOBAN_TILESIZE);
                    break;

                case '$': /* box */
                    rb->lcd_bitmap_part(sokoban_tiles, 0, 2*SOKOBAN_TILESIZE,
                        STRIDE( SCREEN_MAIN,
                                BMPWIDTH_sokoban_tiles,
                                BMPHEIGHT_sokoban_tiles),
                        c, r, SOKOBAN_TILESIZE,SOKOBAN_TILESIZE);
                    break;

                case '*': /* box on goal */
                    rb->lcd_bitmap_part(sokoban_tiles, 0, 3*SOKOBAN_TILESIZE,
                        STRIDE( SCREEN_MAIN,
                                BMPWIDTH_sokoban_tiles,
                                BMPHEIGHT_sokoban_tiles),
                        c, r, SOKOBAN_TILESIZE, SOKOBAN_TILESIZE);
                    break;

                case '.': /* goal */
                    rb->lcd_bitmap_part(sokoban_tiles, 0, 4*SOKOBAN_TILESIZE,
                        STRIDE( SCREEN_MAIN,
                                BMPWIDTH_sokoban_tiles,
                                BMPHEIGHT_sokoban_tiles),
                        c, r, SOKOBAN_TILESIZE, SOKOBAN_TILESIZE);
                    break;

                case '@': /* player */
                    rb->lcd_bitmap_part(sokoban_tiles, 0, 5*SOKOBAN_TILESIZE,
                        STRIDE( SCREEN_MAIN,
                                BMPWIDTH_sokoban_tiles,
                                BMPHEIGHT_sokoban_tiles),
                        c, r, SOKOBAN_TILESIZE, SOKOBAN_TILESIZE);
                    break;

                case '+': /* player on goal */
                    rb->lcd_bitmap_part(sokoban_tiles, 0, 6*SOKOBAN_TILESIZE,
                        STRIDE( SCREEN_MAIN,
                                BMPWIDTH_sokoban_tiles,
                                BMPHEIGHT_sokoban_tiles),
                        c, r, SOKOBAN_TILESIZE, SOKOBAN_TILESIZE);
                    break;
            }
        }
    }

    /* print out the screen */
    rb->lcd_update();
}

static void draw_level(void)
{
    load_level();
    rb->lcd_clear_display();
    update_screen();
}
#endif /* !NATIVE_TOUCH */

static bool save(char *filename, bool solution)
{
    int fd;
    char *loc;
    DIR *dir;
    char dirname[MAX_PATH];

#ifndef NATIVE_TOUCH
    rb->splash(0, "Saving...");
#endif

    /* Create dir if it doesn't exist */
    if ((loc = rb->strrchr(filename, '/')) != NULL) {
        rb->strlcpy(dirname, filename, loc - filename + 1);

        if(!(dir = rb->opendir(dirname)))
            rb->mkdir(dirname);
        else
            rb->closedir(dir);
    }

    if (filename[0] == '\0' ||
        (fd = rb->open(filename, O_WRONLY|O_CREAT|O_TRUNC, 0666)) < 0) {
        show_error(TEXT(SOKOBAN_CANT_OPEN, "Unable to open %s"), filename);
        return false;
    }

    /* Sokoban: S/P for solution/progress : level number : current undo */
    rb->snprintf(buf, sizeof(buf), "Sokoban:%c:%d:%d\n", (solution ? 'S' : 'P'),
                 current_info.level.index + 1, undo_info.current);
    rb->write(fd, buf, rb->strlen(buf));

    /* Filename of levelset */
    rb->write(fd, buffered_boards.filename,
              rb->strlen(buffered_boards.filename));
    rb->write(fd, "\n", 1);

    /* Full undo history */
    rb->write(fd, undo_info.history, undo_info.max);

    rb->close(fd);

    return true;
}

#ifdef NATIVE_TOUCH
static int replay_length;       /* moves in the solution that was opened */
#else
/* Play the solution in the undo history. false: the player has quit; else *n
 * is the move that could not be made, if there was one. */
static bool replay_solution(int len, int *n)
{
    int i;
    int button;
    bool paused = false;
    unsigned short speed = 2;
    int delay[] = {HZ/2, HZ/3, HZ/4, HZ/6, HZ/8, HZ/12, HZ/16, HZ/25};

    rb->lcd_clear_display();
    update_screen();
    rb->sleep(2*delay[speed]);

    /* Replay solution until menu button is pressed */
    i = 0;
    while (true) {
        if (i < len) {
            if (!move(undo_info.history[i], true)) {
                *n = i;
                break;
            }
            rb->lcd_clear_display();
            update_screen();
            i++;
        } else
            paused = true;

        rb->sleep(delay[speed]);

        while ((button = rb->button_get(false)) || paused) {
            switch (button) {
#ifdef HAVE_PAD_BUTTONS
                case BUTTON_PAD_B:
                case BUTTON_PAD_MENU:
                case BUTTON_PAD_HOME:
#endif
                case SOKOBAN_QUIT_REPLAY:
                    /* Pretend the level is complete so we'll quit */
                    current_info.level.boxes_to_go = 0;
                    return false;

#ifdef HAVE_PAD_BUTTONS
                case BUTTON_PAD_A:
#endif
                case SOKOBAN_PAUSE:
                    /* Toggle pause state */
                    paused = !paused;
                    break;

                case SOKOBAN_LEFT:
                case SOKOBAN_LEFT | BUTTON_REPEAT:
                    /* Go back one move */
                    if (paused) {
                        if (undo())
                            i--;
                        rb->lcd_clear_display();
                        update_screen();
                    }
                    break;

                case SOKOBAN_RIGHT:
                case SOKOBAN_RIGHT | BUTTON_REPEAT:
                    /* Go forward one move */
                    if (paused) {
                        if (redo())
                            i++;
                        rb->lcd_clear_display();
                        update_screen();
                    }
                    break;

                case SOKOBAN_UP:
                case SOKOBAN_UP | BUTTON_REPEAT:
                    /* Speed up */
                    if (speed < sizeof(delay)/sizeof(int) - 1)
                        speed++;
                    break;

                case SOKOBAN_DOWN:
                case SOKOBAN_DOWN | BUTTON_REPEAT:
                    /* Slow down */
                    if (speed > 0)
                        speed--;
            }

            if (paused)
                rb->sleep(HZ/33);
        }
    }

    /* If level is complete, wait for keypress before quitting */
    if (current_info.level.boxes_to_go == 0)
        rb->button_get(true);

    return true;
}
#endif

static bool load(char *filename, bool silent)
{
    int fd;
    int i, n;
    int len;
    bool play_solution;

    if (filename[0] == '\0' || (fd = rb->open(filename, O_RDONLY)) < 0) {
        if (!silent)
            show_error(TEXT(SOKOBAN_CANT_OPEN, "Unable to open %s"), filename);
        return false;
    }

    /* Read header, level number, & current undo */
    rb->read_line(fd, buf, sizeof(buf));

    /* If we're opening a level file, not a solution/progress file */
    if (rb->strncmp(buf, "Sokoban", 7) != 0) {
        rb->close(fd);

        rb->strlcpy(buffered_boards.filename, filename,
                    sizeof(buffered_boards.filename));

        if (!read_levels(true))
            return false;

        current_info.level.index = 0;
        load_level();

        /* If there aren't any boxes to go or the player position wasn't set,
         * the file probably wasn't a Sokoban level file */
        if (current_info.level.boxes_to_go == 0 ||
            current_info.player.row == 0 || current_info.player.col == 0) {
            if (!silent)
                show_error(TEXT(SOKOBAN_NOT_LEVELS,
                                "File is not a Sokoban level file"), NULL);
            return false;
        }

    } else {

        /* Read filename of levelset */
        rb->read_line(fd, buffered_boards.filename,
                      sizeof(buffered_boards.filename));

        /* Read full undo history */
        len = rb->read_line(fd, undo_info.history, MAX_UNDOS);

        /* Correct len when trailing \r's or \n's are counted */
        if (len > 2 && undo_info.history[len - 2] == '\0')
            len -= 2;
        else if (len > 1 && undo_info.history[len - 1] == '\0')
            len--;

        rb->close(fd);

        /* Check to see if we're going to play a solution or resume progress */
        play_solution = (buf[8] == 'S');

        /* Get level number */
        for (n = 0, i = 10; buf[i] >= '0' && buf[i] <= '9' && i < 15; i++)
            n = n*10 + buf[i] - '0';
        current_info.level.index = n - 1;

        /* Get undo index */
        for (n = 0, i++; buf[i] >= '0' && buf[i] <= '9' && i < 21; i++)
            n = n*10 + buf[i] - '0';
        if (n > len)
            n = len;
        undo_info.max = len;

        if (current_info.level.index < 0) {
            if (!silent)
                show_error(TEXT(SOKOBAN_LOAD_ERROR, "Error loading level"),
                           NULL);
            return false;
        }
        if (!read_levels(true))
            return false;
        if (current_info.level.index >= current_info.max_level) {
            if (!silent)
                show_error(TEXT(SOKOBAN_LOAD_ERROR, "Error loading level"),
                           NULL);
            return false;
        }

        load_level();

        if (play_solution) {
#ifdef NATIVE_TOUCH
            replay_length = len; /* the replay screen goes through it */
            n = 0;
#else
            if (!replay_solution(len, &n))
                return true;
#endif

        } else {
            /* Advance to current undo */
            for (i = 0; i < n; i++) {
                if (!move(undo_info.history[i], true)) {
                    n = i;
                    break;
                }
            }

#ifndef NATIVE_TOUCH
            rb->button_clear_queue();
            rb->lcd_clear_display();
#endif
        }

        undo_info.current = n;
    }

    return true;
}

/* The usual filename for a solution, in buf */
static void make_solution_name(void)
{
    char *loc;

    /* Set filename to current levelset plus level number
     * and .sok extension. Use SAVE_FOLDER if using the
     * default levelset, since it's in a hidden folder. */
    if (rb->strcmp(buffered_boards.filename,
                   SOKOBAN_LEVELS_FILE) == 0) {
        rb->snprintf(buf, sizeof(buf),
                     "%s/sokoban.%d.sok",
                     SOKOBAN_SAVE_FOLDER,
                     current_info.level.index + 1);
    } else {
        if ((loc = rb->strrchr(buffered_boards.filename,
                               '.')) != NULL)
            *loc = '\0';
        rb->snprintf(buf, sizeof(buf), "%s.%d.sok",
                     buffered_boards.filename,
                     current_info.level.index + 1);
        if (loc != NULL)
            *loc = '.';
    }
}

#ifndef NATIVE_TOUCH
static int sokoban_menu(void)
{
    int button;
    int selection = 0;
    bool menu_quit;
    int start_selected = 0;

    MENUITEM_STRINGLIST(menu, "Sokoban", NULL,
                        "Resume", "Select Level", "Audio Playback", "Keys",
                        "Load Default Level Set", "Quit Without Saving",
                        "Save Progress & Quit");

    do {
        menu_quit = true;
        selection = rb->do_menu(&menu, &start_selected, NULL, false);

        switch (selection) {
            case 0: /* Resume */
                break;

            case 1: /* Select level */
                current_info.level.index++;
                rb->set_int("Select Level", "", UNIT_INT,
                            &current_info.level.index, NULL, 1, 1,
                            current_info.max_level, NULL);
                current_info.level.index--;
                init_undo();
                draw_level();
                break;

            case 2: /* Audio playback control */
                playback_control(NULL);
                menu_quit = false;
                break;

            case 3: /* Keys */
                FOR_NB_SCREENS(i)
                    rb->screens[i]->clear_display();
                rb->lcd_setfont(SOKOBAN_FONT);

#if (CONFIG_KEYPAD == IRIVER_H100_PAD) || \
    (CONFIG_KEYPAD == IRIVER_H300_PAD)
                rb->lcd_putsxy(3,  6, "[STOP] Menu");
                rb->lcd_putsxy(3, 16, "[REC] Undo");
                rb->lcd_putsxy(3, 26, "[MODE] Redo");
                rb->lcd_putsxy(3, 36, "[PLAY+DOWN] Previous Level");
                rb->lcd_putsxy(3, 46, "[PLAY] Restart Level");
                rb->lcd_putsxy(3, 56, "[PLAY+UP] Next Level");
#elif (CONFIG_KEYPAD == IPOD_4G_PAD) || \
      (CONFIG_KEYPAD == IPOD_3G_PAD) || \
      (CONFIG_KEYPAD == IPOD_1G2G_PAD)
                rb->lcd_putsxy(3,  6, "[SELECT+MENU] Menu");
                rb->lcd_putsxy(3, 16, "[SELECT] Undo");
                rb->lcd_putsxy(3, 26, "[SELECT+PLAY] Redo");
                rb->lcd_putsxy(3, 36, "[SELECT+LEFT] Previous Level");
                rb->lcd_putsxy(3, 46, "[SELECT+RIGHT] Next Level");
#elif CONFIG_KEYPAD == IAUDIO_X5M5_PAD
                rb->lcd_putsxy(3,  6, "[POWER] Menu");
                rb->lcd_putsxy(3, 16, "[SELECT] Undo");
                rb->lcd_putsxy(3, 26, "[PLAY] Redo");
                rb->lcd_putsxy(3, 36, "[REC] Restart Level");
#elif CONFIG_KEYPAD == IRIVER_H10_PAD
                rb->lcd_putsxy(3,  6, "[POWER] Menu");
                rb->lcd_putsxy(3, 16, "[REW] Undo");
                rb->lcd_putsxy(3, 26, "[FF] Redo");
                rb->lcd_putsxy(3, 36, "[PLAY+DOWN] Previous Level");
                rb->lcd_putsxy(3, 46, "[PLAY+RIGHT] Restart Level");
                rb->lcd_putsxy(3, 56, "[PLAY+UP] Next Level");
#elif CONFIG_KEYPAD == GIGABEAT_PAD
                rb->lcd_putsxy(3,  6, "[POWER] Menu");
                rb->lcd_putsxy(3, 16, "[SELECT] Undo");
                rb->lcd_putsxy(3, 26, "[A] Redo");
                rb->lcd_putsxy(3, 36, "[VOL-] Previous Level");
                rb->lcd_putsxy(3, 46, "[MENU] Restart Level");
                rb->lcd_putsxy(3, 56, "[VOL+] Next Level");
#elif CONFIG_KEYPAD == SANSA_E200_PAD
                rb->lcd_putsxy(3,  6, "[POWER] Menu");
                rb->lcd_putsxy(3, 16, "[SELECT] Undo");
                rb->lcd_putsxy(3, 26, "[REC] Redo");
                rb->lcd_putsxy(3, 36, "[SELECT+DOWN] Previous Level");
                rb->lcd_putsxy(3, 46, "[SELECT+RIGHT] Restart Level");
                {
                    char keys[24];
                    rb->lcd_putsxy(3, 56, menu_key_words("[SELECT+UP] Next Level",
                                                         keys, sizeof(keys)));
                }
#elif CONFIG_KEYPAD == GIGABEAT_S_PAD
                rb->lcd_putsxy(3,  6, "[MENU] Menu");
                rb->lcd_putsxy(3, 16, "[VOL+] Undo");
                rb->lcd_putsxy(3, 26, "[VOL-] Redo");
                rb->lcd_putsxy(3, 36, "[PREV] Previous Level");
                rb->lcd_putsxy(3, 46, "[PLAY] Restart Level");
                rb->lcd_putsxy(3, 56, "[NEXT] Next Level");
#elif CONFIG_KEYPAD == SANSA_CONNECT_PAD
                rb->lcd_putsxy(3,  6, "[POWER] Menu");
                rb->lcd_putsxy(3, 16, "[PREV] Undo");
                rb->lcd_putsxy(3, 26, "[NEXT] Redo");
                rb->lcd_putsxy(3, 36, "[VOL-] Previous Level");
                rb->lcd_putsxy(3, 46, "[NEXT+PREV] Restart Level");
                rb->lcd_putsxy(3, 56, "[VOL+] Next Level");
#elif CONFIG_KEYPAD == SAMSUNG_YH92X_PAD
                rb->lcd_putsxy(3,  6, "[PLAY] Menu");
                rb->lcd_putsxy(3, 16, "[REW]  Undo");
                rb->lcd_putsxy(3, 26, "[FFWD] Redo");
                rb->lcd_putsxy(3, 36, "[PLAY+DOWN] Previous Level");
                rb->lcd_putsxy(3, 46, "[PLAY+RIGHT] Restart Level");
                rb->lcd_putsxy(3, 56, "[PLAY+UP] Next Level");
#elif CONFIG_KEYPAD == SAMSUNG_YH820_PAD
                rb->lcd_putsxy(3,  6, "[PLAY] Menu");
                rb->lcd_putsxy(3, 16, "[REW]  Undo");
                rb->lcd_putsxy(3, 26, "[FFWD] Redo");
                rb->lcd_putsxy(3, 36, "[REC+DOWN] Prev. Lvl");
                rb->lcd_putsxy(3, 46, "[REC+RIGHT] Rest. Lvl");
                rb->lcd_putsxy(3, 56, "[REC+UP] Next Level");
#endif

#ifdef HAVE_TOUCHSCREEN
                rb->lcd_putsxy(3,  6, SOKOBAN_MENU_NAME " Menu");
                rb->lcd_putsxy(3, 16, SOKOBAN_UNDO_NAME " Undo");
                rb->lcd_putsxy(3, 26, SOKOBAN_REDO_NAME " Redo");
                rb->lcd_putsxy(3, 36, SOKOBAN_PAUSE_NAME " Pause");
                rb->lcd_putsxy(3, 46, SOKOBAN_LEVEL_REPEAT_NAME " Restart Level");
#endif

                FOR_NB_SCREENS(i)
                    rb->screens[i]->update();

                /* Display until keypress */
                do {
                    rb->sleep(HZ/20);
                    button = rb->button_get(false);
                } while (!button || button & BUTTON_REL ||
                         button & BUTTON_REPEAT);

                menu_quit = false;
                break;

            case 4: /* Load default levelset */
                init_boards();
                if (!read_levels(true))
                    return 5; /* Quit */
                load_level();
                break;

            case 5: /* Quit */
                break;

            case 6: /* Save & quit */
                save(SOKOBAN_SAVE_FILE, false);
                rb->reload_directory();
        }

    } while (!menu_quit);

    /* Restore font */
    rb->lcd_setfont(SOKOBAN_FONT);

    FOR_NB_SCREENS(i) {
        rb->screens[i]->clear_display();
        rb->screens[i]->update();
    }

    return selection;
}

static bool sokoban_loop(void)
{
    bool moved;
    int i = 0, button = 0;
#if defined(SOKOBAN_UNDO_PRE) || defined(SOKOBAN_MENU_PRE)
    int lastbutton = 0;
#endif
    int w, h;

    while (true) {
        moved = false;

        button = rb->button_get(true);

        switch(button)
        {
            case SOKOBAN_MENU:
#ifdef SOKOBAN_MENU_PRE
                if (lastbutton != SOKOBAN_MENU_PRE)
                    break;
                /* fallthrough */
#endif
#ifdef SOKOBAN_RC_MENU
            case SOKOBAN_RC_MENU:
#endif
#ifdef HAVE_PAD_BUTTONS
            case BUTTON_PAD_MENU:
#endif
                switch (sokoban_menu()) {
                    case 5: /* Quit */
                    case 6: /* Save & quit */
                        return PLUGIN_OK;
                }
                update_screen();
                break;

            case SOKOBAN_UNDO:
#ifdef SOKOBAN_UNDO_PRE
                if (lastbutton != SOKOBAN_UNDO_PRE)
                    break;
#else       /* repeat can't work here for Ondio, iPod, et al */
            case SOKOBAN_UNDO | BUTTON_REPEAT:
#endif
#ifdef HAVE_PAD_BUTTONS
            case BUTTON_PAD_Y:
            case BUTTON_PAD_Y | BUTTON_REPEAT:
#endif
                undo();
                rb->lcd_clear_display();
                update_screen();
                break;

#ifdef SOKOBAN_REDO
            case SOKOBAN_REDO:
            case SOKOBAN_REDO | BUTTON_REPEAT:
                moved = redo();
                rb->lcd_clear_display();
                update_screen();
                break;
#endif

#ifdef SOKOBAN_LEVEL_UP
            case SOKOBAN_LEVEL_UP:
            case SOKOBAN_LEVEL_UP | BUTTON_REPEAT:
                /* next level */
                init_undo();
                if (current_info.level.index + 1 < current_info.max_level)
                    current_info.level.index++;

                draw_level();
                break;
#endif

#ifdef SOKOBAN_LEVEL_DOWN
            case SOKOBAN_LEVEL_DOWN:
            case SOKOBAN_LEVEL_DOWN | BUTTON_REPEAT:
                /* previous level */
                init_undo();
                if (current_info.level.index > 0)
                    current_info.level.index--;

                draw_level();
                break;
#endif

#ifdef SOKOBAN_LEVEL_REPEAT
            case SOKOBAN_LEVEL_REPEAT:
            case SOKOBAN_LEVEL_REPEAT | BUTTON_REPEAT:
                /* same level */
                init_undo();
                draw_level();
                break;
#endif

#ifdef HAVE_PAD_BUTTONS
            case BUTTON_PAD_X:
            case BUTTON_PAD_X | BUTTON_REPEAT:
                moved = redo();
                rb->lcd_clear_display();
                update_screen();
                break;

            case BUTTON_PAD_R1:
                /* next level */
                init_undo();
                if (current_info.level.index + 1 < current_info.max_level)
                    current_info.level.index++;

                draw_level();
                break;

            case BUTTON_PAD_L1:
                /* previous level */
                init_undo();
                if (current_info.level.index > 0)
                    current_info.level.index--;

                draw_level();
                break;

            case BUTTON_PAD_B:
                /* same level */
                init_undo();
                draw_level();
                break;

            case BUTTON_PAD_HOME:
                return PLUGIN_OK;
#endif

            case SOKOBAN_LEFT:
            case SOKOBAN_LEFT | BUTTON_REPEAT:
                moved = move(SOKOBAN_MOVE_LEFT, false);
                break;

            case SOKOBAN_RIGHT:
            case SOKOBAN_RIGHT | BUTTON_REPEAT:
                moved = move(SOKOBAN_MOVE_RIGHT, false);
                break;

            case SOKOBAN_UP:
            case SOKOBAN_UP | BUTTON_REPEAT:
                moved = move(SOKOBAN_MOVE_UP, false);
                break;

            case SOKOBAN_DOWN:
            case SOKOBAN_DOWN | BUTTON_REPEAT:
                moved = move(SOKOBAN_MOVE_DOWN, false);
                break;

            default:
                if (rb->default_event_handler(button) == SYS_USB_CONNECTED)
                    return PLUGIN_USB_CONNECTED;
                break;
        }
#if defined(SOKOBAN_UNDO_PRE) || defined(SOKOBAN_MENU_PRE)
        lastbutton = button;
#endif

        if (moved) {
            rb->lcd_clear_display();
            update_screen();
        }

        /* We have completed this level */
        if (current_info.level.boxes_to_go == 0) {

            if (moved) {
                rb->lcd_clear_display();

                /* Show level complete message & stats */
                rb->snprintf(buf, sizeof(buf), "Level %d Complete!",
                             current_info.level.index + 1);
                rb->lcd_getstringsize(buf, &w, &h);
                rb->lcd_putsxy(LCD_WIDTH/2 - w/2, LCD_HEIGHT/2 - h*3, buf);

                rb->snprintf(buf, sizeof(buf), "%4d Moves ",
                             current_info.level.moves);
                rb->lcd_getstringsize(buf, &w, &h);
                rb->lcd_putsxy(LCD_WIDTH/2 - w/2, LCD_HEIGHT/2 - h, buf);

                rb->snprintf(buf, sizeof(buf), "%4d Pushes",
                             current_info.level.pushes);
                rb->lcd_getstringsize(buf, &w, &h);
                rb->lcd_putsxy(LCD_WIDTH/2 - w/2, LCD_HEIGHT/2, buf);

                if (undo_info.count < MAX_UNDOS) {
                    rb->snprintf(buf, sizeof(buf), "%s: Save solution",
                                 BUTTON_SAVE_NAME);
                    rb->lcd_getstringsize(buf, &w, &h);
                    rb->lcd_putsxy(LCD_WIDTH/2 - w/2, LCD_HEIGHT/2 + h*2, buf);
                }

                rb->lcd_update();
                rb->sleep(HZ/4);
                rb->button_clear_queue();

                /* Display for 4 seconds or until new keypress */
                for (i = 0; i < 80; i++) {
                    rb->sleep(HZ/20);
                    button = rb->button_get(false);
                    if (button && !(button & BUTTON_REL) &&
                        !(button & BUTTON_REPEAT))
                        break;
                }

                if (button == BUTTON_SAVE) {
                    if (undo_info.count < MAX_UNDOS) {
                        make_solution_name();
                        if (!rb->kbd_input(buf, MAX_PATH, NULL))
                            save(buf, true);
                    } else
                        rb->splash(HZ*2, "Solution too long to save");

                    rb->lcd_setfont(SOKOBAN_FONT); /* Restore font */
                }
            }

            FOR_NB_SCREENS(i) {
                rb->screens[i]->clear_display();
                rb->screens[i]->update();
            }

            current_info.level.index++;

            /* clear undo stats */
            init_undo();

            if (current_info.level.index >= current_info.max_level) {
                /* Show levelset complete message */
                rb->snprintf(buf, sizeof(buf), "You WIN!!");
                rb->lcd_getstringsize(buf, &w, &h);
                rb->lcd_putsxy(LCD_WIDTH/2 - w/2, LCD_HEIGHT/2 - h/2, buf);

                rb->lcd_set_drawmode(DRMODE_COMPLEMENT);
                /* Display for 4 seconds or until keypress */
                for (i = 0; i < 80; i++) {
                    rb->lcd_fillrect(0, 0, LCD_WIDTH, LCD_HEIGHT);
                    rb->lcd_update();
                    rb->sleep(HZ/10);

                    button = rb->button_get(false);
                    if (button && !(button & BUTTON_REL))
                        break;
                }
                rb->lcd_set_drawmode(DRMODE_SOLID);

                /* Reset to first level & show quit menu */
                current_info.level.index = 0;

                switch (sokoban_menu()) {
                    case 5: /* Quit */
                    case 6: /* Save & quit */
                        return PLUGIN_OK;
                }
            }

            load_level();
            update_screen();
        }

    } /* end while */

    return PLUGIN_OK;
}


enum plugin_status plugin_start(const void* parameter)
{
    int w, h;

    (void)(parameter);

    rb->lcd_setfont(SOKOBAN_FONT);

    rb->lcd_clear_display();
    rb->lcd_getstringsize(SOKOBAN_TITLE, &w, &h);
    rb->lcd_putsxy(LCD_WIDTH/2 - w/2, LCD_HEIGHT/2 - h/2, SOKOBAN_TITLE);
    rb->lcd_update();
    rb->sleep(HZ); /* Show title for 1 second */

    init_boards();

    if (parameter == NULL) {
        /* Attempt to resume saved progress, otherwise start at beginning */
        if (!load(SOKOBAN_SAVE_FILE, true)) {
            init_boards();
            if (!read_levels(true))
                return PLUGIN_OK;
            load_level();
        }

    } else {
        /* The plugin is being used to open a file */
        if (load((char*) parameter, false)) {
            /* If we loaded & played a solution, quit */
            if (current_info.level.boxes_to_go == 0)
                return PLUGIN_OK;
        } else
            return PLUGIN_OK;
    }

    rb->lcd_clear_display();
    update_screen();

    return sokoban_loop();
}

#else /* NATIVE_TOUCH */

enum {
    ID_UNDO = 1, ID_REDO, ID_ZOOM, ID_NEXT, ID_SAVE,
    ID_SLOWER, ID_BACK, ID_PLAY, ID_FORWARD, ID_FASTER,
    ID_LEVEL = 100,                     /* the first of the list's */
};

enum {
    CLOSE_TILE = 26,                    /* pixels, in a level that scrolls */
    SMALLEST_TILE = 20,                 /* a level with less scrolls */
    LARGEST_TILE = 40,
    WALK_HZ = 14,                       /* steps a second */
    UNDO_HZ = 10,                       /* while Undo or Redo is held */
    SWIPE = 14,                         /* pixels */
    REPEAT_DELAY = 2 * HZ / 5,          /* a finger held after a swipe */
    MAN_REACH = 34,                     /* a drag from this near moves him */
};

#define WALL_COLOR  0x5C7185
#define BOX_COLOR   0xC58A45
#define HOME_COLOR  0x4F9E5B            /* a box in its place */
#define WOOD_COLOR  0x7A4E2B

static const char step_chars[] = {
    SOKOBAN_MOVE_LEFT, SOKOBAN_MOVE_RIGHT, SOKOBAN_MOVE_UP, SOKOBAN_MOVE_DOWN
};

static enum { PLAYING, LEVEL_DONE, ALL_DONE } phase;
static bool is_changed;                 /* there is progress to save */
static bool is_overview;                /* a large level is shown whole */
static struct ui_anim view_x, view_y;   /* the level's pixel at the board's
                                         * top left */

/* What the ticks are for */
static enum { STILL, WALKING, HELD, UNDOING, REDOING } activity;

/* The step to take from each square to the walk's end */
static char way[ROWS][COLS];

static struct {
    int x, y;                           /* where the finger last turned */
    enum { DRAG_NOTHING, DRAG_MAN, DRAG_VIEW } what;
    char step;                          /* 0: not yet */
    long repeat_tick;
    int view_x, view_y;                 /* where the view was */
} drag;

/* ---- the layout ---- */

struct layout {
    struct rect board, bar;
    int tile;
    bool can_zoom;
};

static struct layout make_layout(void)
{
    struct rect area = ui_screen_area();
    struct layout layout;

    rect_cut_top(&area, ui_metrics.header + 2);
    layout.bar = rect_cut_bottom(&area, ui_metrics.target);
    rect_cut_bottom(&area, ui_metrics.gap / 2);
    area.x = 0;
    area.w = LCD_WIDTH;
    layout.board = area;

    int whole = MIN(area.w / MAX(current_info.level.width, 1),
                    area.h / MAX(current_info.level.height, 1));
    whole = MIN(whole, LARGEST_TILE);
    layout.can_zoom = whole < SMALLEST_TILE;
    layout.tile = layout.can_zoom && !is_overview ? CLOSE_TILE : whole;
    return layout;
}

/* A view that begins at `wanted`, kept on the level; a level smaller than
 * the board is in its middle */
static int bounded_view(int wanted, int level, int window)
{
    if (level <= window)
        return -(window - level) / 2;
    return MAX(MIN(wanted, level - window), 0);
}

static void set_view(const struct layout *layout, int x, int y, int duration)
{
    x = bounded_view(x, current_info.level.width * layout->tile,
                     layout->board.w);
    y = bounded_view(y, current_info.level.height * layout->tile,
                     layout->board.h);
    ui_anim_retarget(&view_x, x, duration);
    ui_anim_retarget(&view_y, y, duration);
    ui_redraw_rect(layout->board);
}

static struct rect square(const struct layout *layout, int row, int col)
{
    return (struct rect){
        layout->board.x + col * layout->tile - ui_anim_value(&view_x),
        layout->board.y + row * layout->tile - ui_anim_value(&view_y),
        layout->tile, layout->tile
    };
}

static struct rect man_square(const struct layout *layout)
{
    return square(layout, current_info.player.row, current_info.player.col);
}

static void center_view(int duration)
{
    struct layout layout = make_layout();
    int x = current_info.player.col * layout.tile + layout.tile / 2;
    int y = current_info.player.row * layout.tile + layout.tile / 2;

    set_view(&layout, x - layout.board.w / 2, y - layout.board.h / 2,
             duration);
}

/* Follow the man before he gets to the edge */
static void keep_man_in_view(const struct layout *layout)
{
    struct rect inside = rect_inset(layout->board, 2 * layout->tile,
                                    2 * layout->tile);
    struct rect level = {
        layout->board.x - view_x.to, layout->board.y - view_y.to,
        current_info.level.width * layout->tile,
        current_info.level.height * layout->tile
    };
    struct rect man = {
        level.x + current_info.player.col * layout->tile,
        level.y + current_info.player.row * layout->tile,
        layout->tile, layout->tile
    };

    if (level.w <= layout->board.w && level.h <= layout->board.h)
        return;
    if (!rect_contains(inside, rect_mid_x(man), rect_mid_y(man)))
        center_view(HZ / 4);
}

/* ---- drawing the board ---- */

static void draw_goal(struct rect r)
{
    ui_ring(rect_mid_x(r), rect_mid_y(r), MAX(r.w / 4, 2), MAX(r.w / 10, 1),
            ui_colors.positive);
}

/* For players with few colours at a time */
static void share_colors(void)
{
    static const ui_color colors[] = {
        WALL_COLOR, BOX_COLOR, HOME_COLOR, WOOD_COLOR,
    };

    ui_use_colors(colors, ARRAYLEN(colors));
}

/* A box in its place has a tick as well as another colour */
static void draw_box(struct rect r, bool is_home)
{
    ui_color color = is_home ? HOME_COLOR : BOX_COLOR;

    r = rect_inset(r, MAX(r.w / 14, 1), MAX(r.w / 14, 1));
    ui_fill_round(r, r.w / 6, color);
    ui_outline_round(r, r.w / 6, MAX(r.w / 12, 1),
                     ui_mix(color, 0x000000, 35));
    if (is_home) {
        ui_icon(rect_inset(r, r.w / 8, r.w / 8), UI_ICON_CHECK, 0xFFFFFF);
        return;
    }
    int edge = r.w / 4;
    ui_line(r.x + edge, r.y + edge, rect_right(r) - 1 - edge,
            rect_bottom(r) - 1 - edge, MAX(r.w / 10, 1), WOOD_COLOR);
    ui_line(r.x + edge, rect_bottom(r) - 1 - edge, rect_right(r) - 1 - edge,
            r.y + edge, MAX(r.w / 10, 1), WOOD_COLOR);
}

static void draw_man(struct rect r)
{
    static const struct ui_stroke body[] = {
        { 50, 38, 50, 62 }, { 50, 44, 24, 54 }, { 50, 44, 76, 54 },
        { 50, 62, 32, 90 }, { 50, 62, 68, 90 },
    };

    ui_strokes(r, body, ARRAYLEN(body), MAX(r.w / 7, 2), ui_colors.text);
    ui_circle(rect_mid_x(r), r.y + r.h / 5, MAX(r.w / 6, 2),
              ui_colors.accent);
}

static void draw_square(struct rect r, char what)
{
    if (what == '#') {
        ui_fill(r, ui_colors.surface);
        ui_fill_round(rect_inset(r, r.w > 16, r.w > 16), r.w / 6, WALL_COLOR);
        return;
    }
    ui_fill(r, ui_colors.surface);
    if (what == '.' || what == '+')
        draw_goal(r);
    if (what == '$' || what == '*')
        draw_box(r, what == '*');
    else if (what == '@' || what == '+')
        draw_man(r);
}

static void draw_board(const struct layout *layout)
{
    struct rect previous = ui_clip(layout->board);

    for (int row = 0; row < current_info.level.height; row++) {
        struct rect r = square(layout, row, 0);
        struct rect whole_row = r;

        whole_row.w *= current_info.level.width;
        if (!ui_visible(whole_row))
            continue;
        for (int col = 0; col < current_info.level.width; col++) {
            char what = current_info.board[row][col];
            if (what != 'X' && ui_visible(r))
                draw_square(r, what);
            r.x += r.w;
        }
    }
    ui_clip_restore(previous);
    if (ui_anim_running(&view_x) || ui_anim_running(&view_y))
        ui_animate(layout->board);
}

/* ---- the game's screen ---- */

/* The two lines at the right of the bar */
static void draw_counts(struct rect r)
{
    char text[48];

    rb->snprintf(text, sizeof(text), ui_tr(SOKOBAN_MOVES),
                 current_info.level.moves);
    ui_text(rect_row(r, 0, 2, 0), text, ui_colors.text, UI_RIGHT);
    rb->snprintf(text, sizeof(text), ui_tr(SOKOBAN_PUSHES),
                 current_info.level.pushes);
    ui_text(rect_row(r, 1, 2, 0), text, ui_colors.text_dim, UI_RIGHT);
}

static void draw_bar(struct rect bar)
{
    ui_icon_button(rect_cut_left(&bar, ui_metrics.target), UI_ICON_UNDO,
                   UI_SECONDARY, ID_UNDO);
    rect_cut_left(&bar, ui_metrics.gap);
    ui_button(rect_cut_left(&bar, ui_metrics.target + 2 * ui_metrics.gap),
              ui_tr(SOKOBAN_REDO), UI_SECONDARY, ID_REDO);
    draw_counts(bar);
}

/* A card over the board: how it went and what next */
static void draw_level_done(struct rect board)
{
    int height = 2 * ui_metrics.button + 2 * ui_metrics.text +
                 5 * ui_metrics.gap;
    struct rect card = rect_centered(board, LCD_WIDTH - 40, height);
    char text[96], moves[40], pushes[40];

    ui_fill_round(card, ui_metrics.radius, ui_colors.surface);
    ui_outline_round(card, ui_metrics.radius, 2, ui_colors.positive);
    card = rect_inset(card, ui_metrics.margin, ui_metrics.gap);
    rb->snprintf(text, sizeof(text), ui_tr(SOKOBAN_LEVEL_COMPLETE),
                 current_info.level.index + 1);
    ui_text(rect_cut_top(&card, ui_metrics.text), text, ui_colors.text,
            UI_CENTER);
    rect_cut_top(&card, ui_metrics.gap);
    rb->snprintf(moves, sizeof(moves),
                 ui_plural(SOKOBAN_COUNT_MOVES, current_info.level.moves),
                 current_info.level.moves);
    rb->snprintf(pushes, sizeof(pushes),
                 ui_plural(SOKOBAN_COUNT_PUSHES, current_info.level.pushes),
                 current_info.level.pushes);
    ui_format(text, sizeof(text), ui_tr(SOKOBAN_RESULT), moves, pushes);
    ui_text(rect_cut_top(&card, ui_metrics.text), text, ui_colors.text_dim,
            UI_CENTER);
    ui_button(rect_cut_bottom(&card, ui_metrics.button),
              ui_tr(SOKOBAN_SAVE_SOLUTION), UI_SECONDARY, ID_SAVE);
    rect_cut_bottom(&card, ui_metrics.gap);
    ui_button(rect_cut_bottom(&card, ui_metrics.button),
              ui_tr(SOKOBAN_NEXT_LEVEL), UI_PRIMARY, ID_NEXT);
}

static void game_draw(void)
{
    struct rect area = ui_screen_area();
    struct layout layout = make_layout();
    char title[48];

    rb->snprintf(title, sizeof(title), ui_tr(SOKOBAN_LEVEL),
                 current_info.level.index + 1);
    ui_header_action(&area, phase == ALL_DONE ? SOKOBAN_TITLE : title, true,
                     layout.can_zoom && phase == PLAYING ? UI_ICON_SEARCH
                                                         : UI_ICON_NONE,
                     ID_ZOOM);
    if (phase == ALL_DONE) {
        ui_message(layout.board, UI_ICON_CHECK, ui_tr(SOKOBAN_WON),
                   ui_tr(SOKOBAN_LAST_LEVEL));
        ui_button(layout.bar, ui_tr(SOKOBAN_FIRST_LEVEL), UI_PRIMARY, ID_NEXT);
        return;
    }
    draw_board(&layout);
    draw_bar(layout.bar);
    if (phase == LEVEL_DONE)
        draw_level_done(layout.board);
}

/* ---- moving ---- */

static void set_activity(int new_activity, int per_second)
{
    activity = new_activity;
    ui_set_tick_rate(per_second);
}

static void stop(void)
{
    set_activity(STILL, 0);
}

/* The man, and what is up to two squares from him, may have changed */
static void redraw_around_man(void)
{
    struct layout layout = make_layout();

    ui_redraw_rect(rect_intersection(
        rect_inset(man_square(&layout), -2 * layout.tile, -2 * layout.tile),
        layout.board));
    ui_redraw_rect(layout.bar);
    keep_man_in_view(&layout);
}

/* The board has changed, by a step, an undo or a redo */
static void board_changed(void)
{
    is_changed = true;
    redraw_around_man();
    if (current_info.level.boxes_to_go == 0) {
        phase = LEVEL_DONE;
        drag.what = DRAG_NOTHING;
        stop();
        ui_redraw();
    }
}

static bool step(char direction)
{
    if (!move(direction, false))
        return false;
    board_changed();
    return true;
}

static bool is_floor(int row, int col)
{
    if (row < 0 || row >= ROWS || col < 0 || col >= COLS)
        return false;

    char what = current_info.board[row][col];
    return what == ' ' || what == '.' || what == '@' || what == '+';
}

/* Fill way[] with the shortest ways to a square from all around it, without
 * pushing. false: the man can't get there, or is there. */
static bool find_way(int row, int col)
{
    static struct Location queue[ROWS * COLS];
    int count = 0;

    memset(way, 0, sizeof(way));
    if (!is_floor(row, col) || (row == current_info.player.row &&
                                col == current_info.player.col))
        return false;
    queue[count++] = (struct Location){ row, col };
    way[row][col] = '.';
    for (int i = 0; i < count; i++)
        for (int d = 0; d < (int)sizeof(step_chars); d++) {
            short d_r = 0, d_c = 0;
            get_delta(step_chars[d], &d_r, &d_c);
            /* the square from which that step comes here */
            struct Location from = { queue[i].row - d_r, queue[i].col - d_c };
            if (!is_floor(from.row, from.col) || way[from.row][from.col])
                continue;
            way[from.row][from.col] = step_chars[d];
            queue[count++] = from;
        }
    return way[current_info.player.row][current_info.player.col] != 0;
}

static bool walk_to(int row, int col)
{
    if (!find_way(row, col))
        return false;
    set_activity(WALKING, WALK_HZ);
    return true;
}

static void walk_on(void)
{
    char next = way[current_info.player.row][current_info.player.col];

    if (next == '.' || !step(next))
        stop();
}

/* The box in a square beside the man is pushed */
static bool push_box(int row, int col)
{
    char what = current_info.board[row][col];

    if (what != '$' && what != '*')
        return false;
    for (int d = 0; d < (int)sizeof(step_chars); d++) {
        short d_r = 0, d_c = 0;
        get_delta(step_chars[d], &d_r, &d_c);
        if (current_info.player.row + d_r == row &&
            current_info.player.col + d_c == col) {
            step(step_chars[d]);
            return true;
        }
    }
    return false;
}

static void tap(int x, int y)
{
    struct layout layout = make_layout();
    struct rect level = square(&layout, 0, 0);
    int row = (y - level.y) / layout.tile, col = (x - level.x) / layout.tile;

    stop();
    if (!rect_contains(layout.board, x, y) || x < level.x || y < level.y ||
        row >= current_info.level.height || col >= current_info.level.width)
        return;
    if (push_box(row, col) || walk_to(row, col))
        return;
    /* the finger may have missed by one: the nearest square first */
    struct rect r = square(&layout, row, col);
    int side_x = x < rect_mid_x(r) ? -1 : 1, side_y = y < rect_mid_y(r) ? -1 : 1;
    bool x_first = abs(x - rect_mid_x(r)) > abs(y - rect_mid_y(r));

    if (is_floor(row, col))
        return;
    if (x_first ? walk_to(row, col + side_x) : walk_to(row + side_y, col))
        return;
    if (x_first)
        walk_to(row + side_y, col);
    else
        walk_to(row, col + side_x);
}

/* ---- drags ---- */

static void drag_begin(const struct ui_event *event)
{
    struct layout layout = make_layout();
    struct rect man = man_square(&layout);
    bool scrolls = current_info.level.width * layout.tile > layout.board.w ||
                   current_info.level.height * layout.tile > layout.board.h;

    drag.x = event->x;
    drag.y = event->y;
    drag.step = 0;
    drag.what = DRAG_NOTHING;
    if (event->target || phase != PLAYING)
        return;
    if (activity == WALKING)
        stop();
    if (!scrolls || MAX(abs(event->x - rect_mid_x(man)),
                        abs(event->y - rect_mid_y(man))) <= MAN_REACH)
        drag.what = DRAG_MAN;
    else
        drag.what = DRAG_VIEW;
    drag.view_x = ui_anim_value(&view_x);
    drag.view_y = ui_anim_value(&view_y);
}

/* A swipe is a step; held, it goes on */
static void drag_man(int x, int y)
{
    int dx = x - drag.x, dy = y - drag.y;
    char direction;

    if (MAX(abs(dx), abs(dy)) < SWIPE)
        return;
    if (abs(dx) > abs(dy))
        direction = dx > 0 ? SOKOBAN_MOVE_RIGHT : SOKOBAN_MOVE_LEFT;
    else
        direction = dy > 0 ? SOKOBAN_MOVE_DOWN : SOKOBAN_MOVE_UP;
    drag.x = x;
    drag.y = y;
    if (direction == drag.step)
        return;                         /* further the same way */
    drag.step = direction;
    drag.repeat_tick = *rb->current_tick + REPEAT_DELAY;
    set_activity(HELD, WALK_HZ);
    step(direction);
}

static void drag_to(const struct ui_event *event)
{
    struct layout layout = make_layout();

    if (drag.what == DRAG_MAN)
        drag_man(event->x, event->y);
    else if (drag.what == DRAG_VIEW)
        set_view(&layout, drag.view_x - (event->x - event->start_x),
                 drag.view_y - (event->y - event->start_y), 0);
}

static void drag_end(void)
{
    drag.what = DRAG_NOTHING;
    if (activity != WALKING)            /* a held swipe or button */
        stop();
}

static void game_tick(void)
{
    switch (activity) {
    case WALKING:
        walk_on();
        break;
    case HELD:
        if (!TIME_BEFORE(*rb->current_tick, drag.repeat_tick) &&
            !step(drag.step))
            stop();
        break;
    case UNDOING:
    case REDOING:
        if (activity == UNDOING ? undo() : redo())
            board_changed();
        else
            stop();
        break;
    default:
        break;
    }
}

/* ---- levels ---- */

/* Show the level that is on the board */
static void show_level(void)
{
    share_colors();
    phase = current_info.level.boxes_to_go == 0 ? LEVEL_DONE : PLAYING;
    drag.what = DRAG_NOTHING;
    is_overview = false;
    stop();
    center_view(0);
    ui_redraw();
}

static void start_level(int index)
{
    current_info.level.index = index;
    init_undo();
    load_level();
    is_changed = true;
    show_level();
}

static void next_level(void)
{
    if (phase == ALL_DONE)
        start_level(0);
    else if (current_info.level.index + 1 < current_info.max_level)
        start_level(current_info.level.index + 1);
    else {
        phase = ALL_DONE;
        ui_redraw();
    }
}

static void save_solution(void)
{
    if (undo_info.count >= MAX_UNDOS) {
        ui_toast(ui_tr(SOKOBAN_TOO_LONG));
        return;
    }
    make_solution_name();
    if (ui_edit_text(buf, MAX_PATH)) {
        char name[MAX_PATH];            /* save() writes through buf */
        rb->strlcpy(name, buf, sizeof(name));
        if (save(name, true))
            ui_toast(ui_tr(SOKOBAN_SAVED));
    }
}

/* ---- the list of levels ---- */

static void draw_level_row(struct rect r, int index, bool focused);

static struct ui_list level_list = {
    .draw_row = draw_level_row, .first_id = ID_LEVEL,
};

static void draw_level_row(struct rect r, int index, bool focused)
{
    char text[48];

    (void)focused;
    rb->snprintf(text, sizeof(text), ui_tr(SOKOBAN_LEVEL), index + 1);
    ui_list_row(r, index == current_info.level.index ? UI_ICON_PLAY
                                                     : UI_ICON_NONE,
                text, NULL);
}

static void levels_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(SOKOBAN_SELECT_LEVEL), false);
    ui_list(area, &level_list);
}

static bool levels_event(const struct ui_event *event)
{
    if (ui_list_event(&level_list, event))
        return true;
    if (event->type != UI_ACTIVATE)
        return false;

    int index = event->target - ID_LEVEL;
    ui_pop();
    start_level(index);
    return true;
}

static const struct ui_screen levels_screen = {
    .name = "levels", .draw = levels_draw, .event = levels_event,
};

static void select_level(void)
{
    level_list.count = current_info.max_level;
    level_list.selected = current_info.level.index;
    ui_push(&levels_screen);
    ui_list_show(&level_list, current_info.level.index);
}

/* ---- the menu ---- */

static void load_default_levels(void)
{
    init_boards();
    if (read_levels(true))
        start_level(0);
    else
        ui_quit();
}

static void open_menu(void)
{
    const char *const entries[] = {
        ui_tr(SOKOBAN_SELECT_LEVEL), ui_tr(SOKOBAN_RESTART_LEVEL),
        ui_tr(SOKOBAN_DEFAULT_LEVELS), ui_tr(LANG_QUIT_WITHOUT_SAVING),
    };
    const struct ui_app_menu menu = {
        .title = SOKOBAN_TITLE, .entries = entries,
        .count = ARRAYLEN(entries),
        .help = ui_tr(SOKOBAN_HELP), .about = ui_tr(SOKOBAN_ABOUT),
    };

    stop();
    switch (ui_app_menu(&menu)) {
    case 0:
        select_level();
        break;
    case 1:
        start_level(current_info.level.index);
        break;
    case 2:
        load_default_levels();
        break;
    case 3:
        is_changed = false;
        ui_quit();
        break;
    }
}

static void activate(int id)
{
    switch (id) {
    case ID_UNDO:
    case ID_REDO:
        stop();
        if (phase == PLAYING && (id == ID_UNDO ? undo() : redo()))
            board_changed();
        break;
    case ID_ZOOM:
        is_overview = !is_overview;
        center_view(0);
        ui_redraw();
        break;
    case ID_NEXT:
        next_level();
        break;
    case ID_SAVE:
        save_solution();
        break;
    }
}

static void hold(int id)
{
    if (phase == PLAYING && (id == ID_UNDO || id == ID_REDO))
        set_activity(id == ID_UNDO ? UNDOING : REDOING, UNDO_HZ);
}

/* A game controller */
static bool key(enum ui_event_type type)
{
    static const char steps[] = {
        [UI_KEY_UP - UI_KEY_UP] = SOKOBAN_MOVE_UP,
        [UI_KEY_DOWN - UI_KEY_UP] = SOKOBAN_MOVE_DOWN,
        [UI_KEY_LEFT - UI_KEY_UP] = SOKOBAN_MOVE_LEFT,
        [UI_KEY_RIGHT - UI_KEY_UP] = SOKOBAN_MOVE_RIGHT,
    };

    if (phase != PLAYING)
        return false;                   /* moves the focus between buttons */
    stop();
    if (type == UI_KEY_SELECT)
        activate(ID_UNDO);
    else
        step(steps[type - UI_KEY_UP]);
    return true;
}

static bool game_event(const struct ui_event *event)
{
    switch (event->type) {
    case UI_TOUCH_DOWN:
        drag_begin(event);
        return false;
    case UI_TOUCH_DRAG:
        drag_to(event);
        return false;                   /* what moves says what to draw */
    case UI_TOUCH_UP:
        drag_end();
        return false;
    case UI_TOUCH_TAP:
        if (phase == PLAYING)
            tap(event->x, event->y);
        return false;
    case UI_ACTIVATE:
        activate(event->target);
        return true;
    case UI_ACTIVATE_LONG:
        hold(event->target);
        return true;
    case UI_KEY_MENU:
        open_menu();
        return true;
    case UI_KEY_UP:
    case UI_KEY_DOWN:
    case UI_KEY_LEFT:
    case UI_KEY_RIGHT:
    case UI_KEY_SELECT:
        return key(event->type);
    default:
        return false;
    }
}

static bool board_owns_drag(int x, int y)
{
    return x >= UI_BACK_EDGE && rect_contains(make_layout().board, x, y);
}

static const struct ui_screen game_screen = {
    .name = "game", .enter = show_level, .draw = game_draw, .event = game_event,
    .tick = game_tick, .owns_drag = board_owns_drag,
};

/* ---- a solution that was opened ---- */

static const unsigned char replay_speeds[] = { 2, 3, 4, 6, 8, 12, 16, 25 };
static int replay_speed = 2;            /* in the table: moves a second */
static bool is_playing;

static void play(bool on)
{
    is_playing = on;
    ui_set_tick_rate(on ? replay_speeds[replay_speed] : 0);
}

static void replay_enter(void)
{
    share_colors();
    center_view(0);
    play(true);
}

static void replay_draw(void)
{
    static const enum ui_icon icons[] = {
        UI_ICON_MINUS, UI_ICON_BACK, UI_ICON_PLAY, UI_ICON_FORWARD,
        UI_ICON_PLUS,
    };
    struct rect area = ui_screen_area();
    struct layout layout = make_layout();
    char title[48], move[8], moves[8];

    rb->snprintf(move, sizeof(move), "%d", undo_info.current);
    rb->snprintf(moves, sizeof(moves), "%d", replay_length);
    ui_format(title, sizeof(title), ui_tr(SOKOBAN_MOVE), move, moves);
    ui_header(&area, title, false);
    draw_board(&layout);
    /* back is at the left in every language */
    bool mirrored = ui_mirror_pause();
    for (int i = 0; i < (int)ARRAYLEN(icons); i++) {
        int id = ID_SLOWER + i;
        ui_icon_button(rect_column(layout.bar, i, ARRAYLEN(icons), 4),
                       id == ID_PLAY && is_playing ? UI_ICON_PAUSE : icons[i],
                       id == ID_PLAY ? UI_PRIMARY : UI_SECONDARY, id);
    }
    ui_mirror_resume(mirrored);
}

static void replay_moved(bool moved)
{
    if (moved) {
        redraw_around_man();
        ui_redraw_rect((struct rect){ 0, 0, LCD_WIDTH, ui_metrics.header });
        return;
    }
    play(false);
    ui_redraw();
    /* not a whole solution, or one for another level: go on from here */
    if (current_info.level.boxes_to_go != 0 && undo_info.count > 0)
        ui_replace(&game_screen);
}

static void replay_tick(void)
{
    replay_moved(redo());
}

static void replay_activate(int id)
{
    switch (id) {
    case ID_PLAY:
        play(!is_playing);
        break;
    case ID_BACK:
        play(false);
        if (undo())
            redraw_around_man();
        break;
    case ID_FORWARD:
        play(false);
        if (redo())
            redraw_around_man();
        break;
    case ID_SLOWER:
        replay_speed = MAX(replay_speed - 1, 0);
        play(is_playing);
        break;
    case ID_FASTER:
        replay_speed = MIN(replay_speed + 1, (int)sizeof(replay_speeds) - 1);
        play(is_playing);
        break;
    }
    ui_redraw();
}

static bool replay_event(const struct ui_event *event)
{
    if (event->type != UI_ACTIVATE)
        return false;
    replay_activate(event->target);
    return true;
}

static const struct ui_screen replay_screen = {
    .name = "replay", .enter = replay_enter, .draw = replay_draw,
    .event = replay_event, .tick = replay_tick,
};

/* ---- */

static void save_progress(enum plugin_status status)
{
    (void)status;
    if (is_changed)
        save(SOKOBAN_SAVE_FILE, false);
}

/* What was opened, else the saved progress, else the first level */
static bool load_start(const char *filename)
{
    init_boards();
    if (filename)
        return load((char *)filename, false);
    if (load(SOKOBAN_SAVE_FILE, true))
        return true;
    init_boards();
    if (!read_levels(true))
        return false;
    load_level();
    return true;
}

enum plugin_status plugin_start(const void *parameter)
{
    ui_texts_load(&sokoban_texts);      /* what fails now says so */
    if (!load_start(parameter))
        return PLUGIN_OK;

    const struct ui_app sokoban = {
        .name = "sokoban",
        .first = replay_length ? &replay_screen : &game_screen,
        .leave = save_progress, .texts = &sokoban_texts,
    };

    ui_is_running = true;
    return ui_run(&sokoban);
}

#endif /* NATIVE_TOUCH */
