/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2002 Frederic Dang Ngoc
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
#include "lib/ui/ui.h"
#include "plugintexts/star.h"
#include "plugintexts/star_english.h"
#else
#include "lib/display_text.h"
#include "lib/playback_control.h"
#endif



/* size of a level in file */
#define STAR_LEVEL_SIZE    ((STAR_WIDTH + 1) * STAR_HEIGHT + 1)

/* size of the game board */
#define STAR_WIDTH      16
#define STAR_HEIGHT      9

/* number of level */
#define STAR_LEVEL_COUNT 20

/* values of object in the board */
#define STAR_VOID       '.'
#define STAR_WALL       '*'
#define STAR_STAR       'o'
#define STAR_BALL       'X'
#define STAR_BLOCK      'x'

#ifndef NATIVE_TOUCH

/* sleep time between two frames */
#if (LCD_HEIGHT * LCD_WIDTH >= 70000) && defined(IPOD_ARCH)
/* iPod 5G LCD is *slow* */
#define STAR_SLEEP rb->yield();
#elif (LCD_HEIGHT * LCD_WIDTH >= 30000)
#define STAR_SLEEP rb->sleep(0);
#else
#define STAR_SLEEP rb->sleep(1);
#endif

/* variable button definitions */
#if (CONFIG_KEYPAD == IRIVER_H100_PAD) || \
    (CONFIG_KEYPAD == IRIVER_H300_PAD)
#define STAR_QUIT           BUTTON_OFF
#define STAR_LEFT           BUTTON_LEFT
#define STAR_RIGHT          BUTTON_RIGHT
#define STAR_UP             BUTTON_UP
#define STAR_DOWN           BUTTON_DOWN
#define STAR_TOGGLE_CONTROL BUTTON_MODE
#define STAR_TOGGLE_CONTROL2 BUTTON_SELECT
#define STAR_LEVEL_UP       (BUTTON_ON | BUTTON_RIGHT)
#define STAR_LEVEL_DOWN     (BUTTON_ON | BUTTON_LEFT)
#define STAR_LEVEL_REPEAT   (BUTTON_ON | BUTTON_SELECT)
#define STAR_TOGGLE_CONTROL_NAME "MODE/SELECT"
#define STAR_QUIT_NAME      "OFF"
#define STAR_LEVEL_UP_NAME  "ON + RIGHT"
#define STAR_LEVEL_DOWN_NAME "ON + LEFT"
#define STAR_LEVEL_REPEAT_NAME "ON + NAVI"

#define STAR_RC_QUIT BUTTON_RC_STOP
#elif (CONFIG_KEYPAD == IPOD_4G_PAD) || \
      (CONFIG_KEYPAD == IPOD_3G_PAD) || \
      (CONFIG_KEYPAD == IPOD_1G2G_PAD)

#define STAR_QUIT           (BUTTON_SELECT | BUTTON_REPEAT)
#define STAR_LEFT           BUTTON_LEFT
#define STAR_RIGHT          BUTTON_RIGHT
#define STAR_UP             BUTTON_MENU
#define STAR_DOWN           BUTTON_PLAY
#define STAR_TOGGLE_CONTROL_PRE BUTTON_SELECT
#define STAR_TOGGLE_CONTROL (BUTTON_SELECT | BUTTON_REL)
#define STAR_LEVEL_UP       (BUTTON_SELECT | BUTTON_RIGHT)
#define STAR_LEVEL_DOWN     (BUTTON_SELECT | BUTTON_LEFT)
#define STAR_LEVEL_REPEAT   (BUTTON_SELECT | BUTTON_PLAY)
#define STAR_TOGGLE_CONTROL_NAME "SELECT"
#define STAR_QUIT_NAME      "Long SELECT"
#define STAR_LEVEL_UP_NAME  "S >"
#define STAR_LEVEL_DOWN_NAME "S <"
#define STAR_LEVEL_REPEAT_NAME "S + PLAY"

#elif (CONFIG_KEYPAD == IAUDIO_X5M5_PAD)

#define STAR_QUIT           BUTTON_POWER
#define STAR_LEFT           BUTTON_LEFT
#define STAR_RIGHT          BUTTON_RIGHT
#define STAR_UP             BUTTON_UP
#define STAR_DOWN           BUTTON_DOWN
#define STAR_TOGGLE_CONTROL BUTTON_SELECT
#define STAR_LEVEL_UP_PRE   BUTTON_REC
#define STAR_LEVEL_UP       (BUTTON_REC|BUTTON_REL)
#define STAR_LEVEL_DOWN_PRE BUTTON_REC
#define STAR_LEVEL_DOWN     (BUTTON_REC|BUTTON_REPEAT)
#define STAR_LEVEL_REPEAT   BUTTON_PLAY
#define STAR_TOGGLE_CONTROL_NAME "SELECT"
#define STAR_QUIT_NAME      "POWER"
#define STAR_LEVEL_UP_NAME  "REC"
#define STAR_LEVEL_DOWN_NAME "REC.."
#define STAR_LEVEL_REPEAT_NAME "PLAY"

#elif (CONFIG_KEYPAD == GIGABEAT_PAD)

#define STAR_QUIT           BUTTON_POWER
#define STAR_LEFT           BUTTON_LEFT
#define STAR_RIGHT          BUTTON_RIGHT
#define STAR_UP             BUTTON_UP
#define STAR_DOWN           BUTTON_DOWN
#define STAR_TOGGLE_CONTROL BUTTON_SELECT
#define STAR_LEVEL_UP       BUTTON_VOL_UP
#define STAR_LEVEL_DOWN     BUTTON_VOL_DOWN
#define STAR_LEVEL_REPEAT   BUTTON_A
#define STAR_TOGGLE_CONTROL_NAME "SELECT"
#define STAR_QUIT_NAME      "POWER"
#define STAR_LEVEL_UP_NAME  "VOL UP"
#define STAR_LEVEL_DOWN_NAME "VOL DOWN"
#define STAR_LEVEL_REPEAT_NAME "A"

#elif (CONFIG_KEYPAD == SANSA_E200_PAD) || \
(CONFIG_KEYPAD == SANSA_C200_PAD) || \
(CONFIG_KEYPAD == SANSA_CLIP_PAD) || \
(CONFIG_KEYPAD == SANSA_M200_PAD)

#define STAR_QUIT           BUTTON_POWER
#define STAR_LEFT           BUTTON_LEFT
#define STAR_RIGHT          BUTTON_RIGHT
#define STAR_UP             BUTTON_UP
#define STAR_DOWN           BUTTON_DOWN
#define STAR_TOGGLE_CONTROL BUTTON_SELECT
#define STAR_LEVEL_UP      (BUTTON_SELECT | BUTTON_RIGHT)
#define STAR_LEVEL_DOWN    (BUTTON_SELECT | BUTTON_LEFT)
#define STAR_LEVEL_REPEAT  (BUTTON_SELECT | BUTTON_DOWN)
#define STAR_TOGGLE_CONTROL_NAME "SELECT"
#define STAR_QUIT_NAME      "POWER"
#define STAR_LEVEL_UP_NAME  "SELECT + RIGHT"
#define STAR_LEVEL_DOWN_NAME "SELECT + LEFT"
#define STAR_LEVEL_REPEAT_NAME "SELECT + DOWN"

#elif (CONFIG_KEYPAD == SANSA_FUZE_PAD)

#define STAR_QUIT           (BUTTON_HOME|BUTTON_REPEAT)
#define STAR_LEFT           BUTTON_LEFT
#define STAR_RIGHT          BUTTON_RIGHT
#define STAR_UP             BUTTON_UP
#define STAR_DOWN           BUTTON_DOWN
#define STAR_TOGGLE_CONTROL BUTTON_SELECT
#define STAR_LEVEL_UP      (BUTTON_SELECT | BUTTON_RIGHT)
#define STAR_LEVEL_DOWN    (BUTTON_SELECT | BUTTON_LEFT)
#define STAR_LEVEL_REPEAT  (BUTTON_SELECT | BUTTON_DOWN)
#define STAR_TOGGLE_CONTROL_NAME "SELECT"
#define STAR_QUIT_NAME      "HOME"
#define STAR_LEVEL_UP_NAME  "SELECT + RIGHT"
#define STAR_LEVEL_DOWN_NAME "SELECT + LEFT"
#define STAR_LEVEL_REPEAT_NAME "SELECT + DOWN"

#elif (CONFIG_KEYPAD == IRIVER_H10_PAD)

#define STAR_QUIT           BUTTON_POWER
#define STAR_LEFT           BUTTON_LEFT
#define STAR_RIGHT          BUTTON_RIGHT
#define STAR_UP             BUTTON_SCROLL_UP
#define STAR_DOWN           BUTTON_SCROLL_DOWN
#define STAR_TOGGLE_CONTROL BUTTON_REW
#define STAR_LEVEL_UP       (BUTTON_PLAY | BUTTON_SCROLL_UP)
#define STAR_LEVEL_DOWN     (BUTTON_PLAY | BUTTON_SCROLL_DOWN)
#define STAR_LEVEL_REPEAT   (BUTTON_PLAY | BUTTON_RIGHT)
#define STAR_TOGGLE_CONTROL_NAME "REW"
#define STAR_QUIT_NAME      "POWER"
#define STAR_LEVEL_UP_NAME  "PLAY+UP"
#define STAR_LEVEL_DOWN_NAME "PLAY+DOWN"
#define STAR_LEVEL_REPEAT_NAME "PLAY+RIGHT"

#elif (CONFIG_KEYPAD == GIGABEAT_S_PAD)

#define STAR_QUIT           BUTTON_BACK
#define STAR_LEFT           BUTTON_LEFT
#define STAR_RIGHT          BUTTON_RIGHT
#define STAR_UP             BUTTON_UP
#define STAR_DOWN           BUTTON_DOWN
#define STAR_TOGGLE_CONTROL BUTTON_SELECT
#define STAR_LEVEL_UP       BUTTON_VOL_UP
#define STAR_LEVEL_DOWN     BUTTON_VOL_DOWN
#define STAR_LEVEL_REPEAT   BUTTON_MENU
#define STAR_TOGGLE_CONTROL_NAME "SELECT"
#define STAR_QUIT_NAME      "BACK"
#define STAR_LEVEL_UP_NAME  "VOL UP"
#define STAR_LEVEL_DOWN_NAME "VOL DOWN"
#define STAR_LEVEL_REPEAT_NAME "MENU"

#elif (CONFIG_KEYPAD == MROBE100_PAD)

#define STAR_QUIT           BUTTON_POWER
#define STAR_LEFT           BUTTON_LEFT
#define STAR_RIGHT          BUTTON_RIGHT
#define STAR_UP             BUTTON_UP
#define STAR_DOWN           BUTTON_DOWN
#define STAR_TOGGLE_CONTROL BUTTON_SELECT
#define STAR_LEVEL_UP       BUTTON_PLAY
#define STAR_LEVEL_DOWN     BUTTON_MENU
#define STAR_LEVEL_REPEAT   BUTTON_DISPLAY
#define STAR_TOGGLE_CONTROL_NAME "SELECT"
#define STAR_QUIT_NAME      "POWER"
#define STAR_LEVEL_UP_NAME  "PLAY"
#define STAR_LEVEL_DOWN_NAME "MENU"
#define STAR_LEVEL_REPEAT_NAME "DISPLAY"

#elif CONFIG_KEYPAD == IAUDIO_M3_PAD

#define STAR_QUIT           BUTTON_RC_REC
#define STAR_LEFT           BUTTON_RC_REW
#define STAR_RIGHT          BUTTON_RC_FF
#define STAR_UP             BUTTON_RC_VOL_UP
#define STAR_DOWN           BUTTON_RC_VOL_DOWN
#define STAR_TOGGLE_CONTROL BUTTON_RC_MODE
#define STAR_LEVEL_UP       (BUTTON_RC_PLAY|BUTTON_RC_VOL_UP)
#define STAR_LEVEL_DOWN     (BUTTON_RC_PLAY|BUTTON_RC_VOL_DOWN)
#define STAR_LEVEL_REPEAT   (BUTTON_RC_PLAY|BUTTON_RC_MENU)
#define STAR_TOGGLE_CONTROL_NAME "MODE"
#define STAR_QUIT_NAME      "REC"
#define STAR_LEVEL_UP_NAME  "PLAY+VOL+"
#define STAR_LEVEL_DOWN_NAME "PLAY+VOL-"
#define STAR_LEVEL_REPEAT_NAME "PLAY+MENU"

#elif (CONFIG_KEYPAD == COWON_D2_PAD)

#define STAR_QUIT           BUTTON_POWER
#define STAR_QUIT_NAME      "POWER"

#elif CONFIG_KEYPAD == CREATIVE_ZENXFI3_PAD

#define STAR_QUIT           BUTTON_POWER
#define STAR_LEFT           BUTTON_BACK
#define STAR_RIGHT          BUTTON_MENU
#define STAR_UP             BUTTON_UP
#define STAR_DOWN           BUTTON_DOWN
#define STAR_TOGGLE_CONTROL BUTTON_PLAY
#define STAR_LEVEL_UP       BUTTON_VOL_UP
#define STAR_LEVEL_DOWN     BUTTON_VOL_DOWN
#define STAR_LEVEL_REPEAT  (BUTTON_PLAY | BUTTON_REPEAT)
#define STAR_TOGGLE_CONTROL_NAME "PLAY"
#define STAR_QUIT_NAME      "POWER"
#define STAR_LEVEL_UP_NAME  "VOL+"
#define STAR_LEVEL_DOWN_NAME "VOL-"
#define STAR_LEVEL_REPEAT_NAME "Hold PLAY button"

#elif CONFIG_KEYPAD == PHILIPS_HDD1630_PAD

#define STAR_QUIT           BUTTON_POWER
#define STAR_LEFT           BUTTON_LEFT
#define STAR_RIGHT          BUTTON_RIGHT
#define STAR_UP             BUTTON_UP
#define STAR_DOWN           BUTTON_DOWN
#define STAR_TOGGLE_CONTROL BUTTON_SELECT
#define STAR_LEVEL_UP       BUTTON_VOL_UP
#define STAR_LEVEL_DOWN     BUTTON_VOL_DOWN
#define STAR_LEVEL_REPEAT   BUTTON_VIEW
#define STAR_TOGGLE_CONTROL_NAME "SELECT"
#define STAR_QUIT_NAME      "POWER"
#define STAR_LEVEL_UP_NAME  "VOL UP"
#define STAR_LEVEL_DOWN_NAME "VOL DOWN"
#define STAR_LEVEL_REPEAT_NAME "VIEW"

#elif CONFIG_KEYPAD == PHILIPS_HDD6330_PAD

#define STAR_QUIT           BUTTON_POWER
#define STAR_LEFT           BUTTON_LEFT
#define STAR_RIGHT          BUTTON_RIGHT
#define STAR_UP             BUTTON_UP
#define STAR_DOWN           BUTTON_DOWN
#define STAR_TOGGLE_CONTROL BUTTON_PLAY
#define STAR_LEVEL_UP       BUTTON_VOL_UP
#define STAR_LEVEL_DOWN     BUTTON_VOL_DOWN
#define STAR_LEVEL_REPEAT   BUTTON_NEXT
#define STAR_TOGGLE_CONTROL_NAME "PLAY"
#define STAR_QUIT_NAME      "POWER"
#define STAR_LEVEL_UP_NAME  "VOL +"
#define STAR_LEVEL_DOWN_NAME "VOL -"
#define STAR_LEVEL_REPEAT_NAME "NEXT"

#elif CONFIG_KEYPAD == PHILIPS_SA9200_PAD

#define STAR_QUIT           BUTTON_POWER
#define STAR_LEFT           BUTTON_PREV
#define STAR_RIGHT          BUTTON_NEXT
#define STAR_UP             BUTTON_UP
#define STAR_DOWN           BUTTON_DOWN
#define STAR_TOGGLE_CONTROL BUTTON_PLAY
#define STAR_LEVEL_UP       BUTTON_VOL_UP
#define STAR_LEVEL_DOWN     BUTTON_VOL_DOWN
#define STAR_LEVEL_REPEAT   BUTTON_RIGHT
#define STAR_TOGGLE_CONTROL_NAME "PLAY"
#define STAR_QUIT_NAME      "POWER"
#define STAR_LEVEL_UP_NAME  "VOL UP"
#define STAR_LEVEL_DOWN_NAME "VOL DOWN"
#define STAR_LEVEL_REPEAT_NAME "RIGHT"

#elif CONFIG_KEYPAD == ONDAVX747_PAD

#define STAR_QUIT           BUTTON_POWER
#define STAR_QUIT_NAME      "POWER"

#elif CONFIG_KEYPAD == TS28_PAD

#define STAR_QUIT           BUTTON_BACK
#define STAR_QUIT_NAME      "BACK"

#elif (CONFIG_KEYPAD == ONDAVX777_PAD)
#define STAR_QUIT           BUTTON_POWER
#define STAR_QUIT_NAME      "POWER"

#elif CONFIG_KEYPAD == MROBE500_PAD
#define STAR_QUIT           BUTTON_POWER
#define STAR_QUIT_NAME      "POWER"

#elif CONFIG_KEYPAD == SAMSUNG_YH820_PAD

#define STAR_QUIT           (BUTTON_REW|BUTTON_REPEAT)
#define STAR_LEFT           BUTTON_LEFT
#define STAR_RIGHT          BUTTON_RIGHT
#define STAR_UP             BUTTON_UP
#define STAR_DOWN           BUTTON_DOWN
#define STAR_LEVEL_UP       (BUTTON_REC|BUTTON_UP)
#define STAR_LEVEL_DOWN     (BUTTON_REC|BUTTON_DOWN)
#define STAR_TOGGLE_CONTROL BUTTON_PLAY
#define STAR_LEVEL_REPEAT_PRE BUTTON_FFWD
#define STAR_LEVEL_REPEAT   (BUTTON_FFWD|BUTTON_REPEAT)
#define STAR_TOGGLE_CONTROL_NAME "PLAY"
#define STAR_QUIT_NAME          "LONG REW"
#define STAR_LEVEL_UP_NAME      "REC+UP"
#define STAR_LEVEL_DOWN_NAME    "REC+DOWN"
#define STAR_LEVEL_REPEAT_NAME  "LONG FFWD"

#elif CONFIG_KEYPAD == SAMSUNG_YH92X_PAD

#define STAR_QUIT           (BUTTON_REW|BUTTON_REPEAT)
#define STAR_LEFT           BUTTON_LEFT
#define STAR_RIGHT          BUTTON_RIGHT
#define STAR_UP             BUTTON_UP
#define STAR_DOWN           BUTTON_DOWN
#define STAR_LEVEL_UP       (BUTTON_FFWD|BUTTON_UP)
#define STAR_LEVEL_DOWN     (BUTTON_FFWD|BUTTON_DOWN)
#define STAR_TOGGLE_CONTROL (BUTTON_PLAY|BUTTON_REL)
#define STAR_LEVEL_REPEAT_PRE (BUTTON_FFWD|BUTTON_REPEAT)
#define STAR_LEVEL_REPEAT   (BUTTON_FFWD|BUTTON_REL)
#define STAR_TOGGLE_CONTROL_NAME "PLAY"
#define STAR_QUIT_NAME          "LONG REW"
#define STAR_LEVEL_UP_NAME      "FFWD+UP"
#define STAR_LEVEL_DOWN_NAME    "FFWD+DOWN"
#define STAR_LEVEL_REPEAT_NAME  "LONG FFWD"

#elif CONFIG_KEYPAD == PBELL_VIBE500_PAD

#define STAR_QUIT           BUTTON_REC
#define STAR_LEFT           BUTTON_PREV
#define STAR_RIGHT          BUTTON_NEXT
#define STAR_UP             BUTTON_UP
#define STAR_DOWN           BUTTON_DOWN
#define STAR_TOGGLE_CONTROL BUTTON_PLAY
#define STAR_LEVEL_UP       BUTTON_OK
#define STAR_LEVEL_DOWN     BUTTON_CANCEL
#define STAR_LEVEL_REPEAT   BUTTON_MENU
#define STAR_TOGGLE_CONTROL_NAME "PLAY"
#define STAR_QUIT_NAME      "REC"
#define STAR_LEVEL_UP_NAME  "OK"
#define STAR_LEVEL_DOWN_NAME "CANCEL"
#define STAR_LEVEL_REPEAT_NAME "MENU"

#elif CONFIG_KEYPAD == MPIO_HD200_PAD

#define STAR_QUIT           (BUTTON_REC | BUTTON_PLAY)
#define STAR_LEFT           BUTTON_VOL_DOWN
#define STAR_RIGHT          BUTTON_VOL_UP
#define STAR_UP             BUTTON_REW
#define STAR_DOWN           BUTTON_FF
#define STAR_TOGGLE_CONTROL_PRE BUTTON_FUNC
#define STAR_TOGGLE_CONTROL (BUTTON_FUNC | BUTTON_REL)
#define STAR_LEVEL_UP       BUTTON_PLAY
#define STAR_LEVEL_DOWN     BUTTON_REC
#define STAR_LEVEL_REPEAT   (BUTTON_FUNC | BUTTON_REPEAT)
#define STAR_TOGGLE_CONTROL_NAME "FUNC"
#define STAR_QUIT_NAME      "REC + PLAY"
#define STAR_LEVEL_UP_NAME  "PLAY"
#define STAR_LEVEL_DOWN_NAME "REC"
#define STAR_LEVEL_REPEAT_NAME "FUNC LONG"

#elif CONFIG_KEYPAD == MPIO_HD300_PAD

#define STAR_QUIT           (BUTTON_MENU | BUTTON_REPEAT)
#define STAR_LEFT           BUTTON_REW
#define STAR_RIGHT          BUTTON_FF
#define STAR_UP             BUTTON_UP
#define STAR_DOWN           BUTTON_DOWN
#define STAR_TOGGLE_CONTROL_PRE BUTTON_ENTER
#define STAR_TOGGLE_CONTROL (BUTTON_ENTER | BUTTON_REL)
#define STAR_LEVEL_UP       (BUTTON_PLAY | BUTTON_FF)
#define STAR_LEVEL_DOWN     (BUTTON_PLAY | BUTTON_REW)
#define STAR_LEVEL_REPEAT   (BUTTON_PLAY | BUTTON_REPEAT)
#define STAR_TOGGLE_CONTROL_NAME "ENTER"
#define STAR_QUIT_NAME      "LONG MENU"
#define STAR_LEVEL_UP_NAME  "PLAY + FF"
#define STAR_LEVEL_DOWN_NAME "PLAY + REW"
#define STAR_LEVEL_REPEAT_NAME "LONG PLAY"

#elif CONFIG_KEYPAD == SANSA_FUZEPLUS_PAD

#define STAR_QUIT           BUTTON_POWER
#define STAR_LEFT           BUTTON_LEFT
#define STAR_RIGHT          BUTTON_RIGHT
#define STAR_UP             BUTTON_UP
#define STAR_DOWN           BUTTON_DOWN
#define STAR_TOGGLE_CONTROL BUTTON_PLAYPAUSE
#define STAR_LEVEL_UP       BUTTON_VOL_UP
#define STAR_LEVEL_DOWN     BUTTON_VOL_DOWN
#define STAR_LEVEL_REPEAT   (BUTTON_BACK | BUTTON_REPEAT)
#define STAR_TOGGLE_CONTROL_NAME "SELECT"
#define STAR_QUIT_NAME      "POWER"
#define STAR_LEVEL_UP_NAME  "Vol+"
#define STAR_LEVEL_DOWN_NAME "Vol-"
#define STAR_LEVEL_REPEAT_NAME "BACK LONG"

#elif CONFIG_KEYPAD == SANSA_CONNECT_PAD

#define STAR_QUIT           BUTTON_POWER
#define STAR_LEFT           BUTTON_LEFT
#define STAR_RIGHT          BUTTON_RIGHT
#define STAR_UP             BUTTON_UP
#define STAR_DOWN           BUTTON_DOWN
#define STAR_TOGGLE_CONTROL BUTTON_SELECT
#define STAR_LEVEL_UP       BUTTON_VOL_UP
#define STAR_LEVEL_DOWN     BUTTON_VOL_DOWN
#define STAR_LEVEL_REPEAT   (BUTTON_PREV | BUTTON_REPEAT)
#define STAR_TOGGLE_CONTROL_NAME "SELECT"
#define STAR_QUIT_NAME      "POWER"
#define STAR_LEVEL_UP_NAME  "Vol+"
#define STAR_LEVEL_DOWN_NAME "Vol-"
#define STAR_LEVEL_REPEAT_NAME "PREV LONG"

#elif (CONFIG_KEYPAD == SAMSUNG_YPR0_PAD)

#define STAR_QUIT           BUTTON_BACK
#define STAR_LEFT           BUTTON_LEFT
#define STAR_RIGHT          BUTTON_RIGHT
#define STAR_UP             BUTTON_UP
#define STAR_DOWN           BUTTON_DOWN
#define STAR_TOGGLE_CONTROL BUTTON_SELECT
#define STAR_LEVEL_UP       BUTTON_MENU
#define STAR_LEVEL_DOWN     BUTTON_POWER
#define STAR_LEVEL_REPEAT   BUTTON_USER
#define STAR_TOGGLE_CONTROL_NAME "Select"
#define STAR_QUIT_NAME      "Back"
#define STAR_LEVEL_UP_NAME  "Menu"
#define STAR_LEVEL_DOWN_NAME "Power"
#define STAR_LEVEL_REPEAT_NAME "User"

#elif (CONFIG_KEYPAD == HM60X_PAD)

#define STAR_QUIT           BUTTON_POWER
#define STAR_LEFT           BUTTON_LEFT
#define STAR_RIGHT          BUTTON_RIGHT
#define STAR_UP             BUTTON_UP
#define STAR_DOWN           BUTTON_DOWN
#define STAR_TOGGLE_CONTROL BUTTON_SELECT
#define STAR_LEVEL_UP       (BUTTON_POWER | BUTTON_UP)
#define STAR_LEVEL_DOWN     (BUTTON_POWER | BUTTON_DOWN)
#define STAR_LEVEL_REPEAT   (BUTTON_POWER | BUTTON_SELECT)
#define STAR_TOGGLE_CONTROL_NAME "SELECT"
#define STAR_QUIT_NAME      "POWER"
#define STAR_LEVEL_UP_NAME  "POWER + UP"
#define STAR_LEVEL_DOWN_NAME "POWER + DOWN"
#define STAR_LEVEL_REPEAT_NAME "POWER + SELECT"

#elif (CONFIG_KEYPAD == HM801_PAD)

#define STAR_QUIT           BUTTON_POWER
#define STAR_LEFT           BUTTON_LEFT
#define STAR_RIGHT          BUTTON_RIGHT
#define STAR_UP             BUTTON_UP
#define STAR_DOWN           BUTTON_DOWN
#define STAR_TOGGLE_CONTROL BUTTON_SELECT
#define STAR_LEVEL_UP       BUTTON_NEXT
#define STAR_LEVEL_DOWN     BUTTON_PREV
#define STAR_LEVEL_REPEAT   BUTTON_PLAY
#define STAR_TOGGLE_CONTROL_NAME "SELECT"
#define STAR_QUIT_NAME           "POWER"
#define STAR_LEVEL_UP_NAME       "NEXT"
#define STAR_LEVEL_DOWN_NAME     "PREV"
#define STAR_LEVEL_REPEAT_NAME   "PLAY"

#elif CONFIG_KEYPAD == SONY_NWZ_PAD
#define STAR_QUIT                BUTTON_BACK
#define STAR_LEFT                BUTTON_LEFT
#define STAR_RIGHT               BUTTON_RIGHT
#define STAR_UP                  BUTTON_UP
#define STAR_DOWN                BUTTON_DOWN
#define STAR_TOGGLE_CONTROL      BUTTON_PLAY
#define STAR_LEVEL_UP            (BUTTON_POWER|BUTTON_UP)
#define STAR_LEVEL_DOWN          (BUTTON_POWER|BUTTON_DOWN)
#define STAR_LEVEL_REPEAT        (BUTTON_POWER|BUTTON_PLAY)
#define STAR_LEVEL_UP_NAME       "Option+Up"
#define STAR_LEVEL_DOWN_NAME     "Option+Down"
#define STAR_LEVEL_REPEAT_NAME   "Option+Play"
#define STAR_TOGGLE_CONTROL_NAME "Play"
#define STAR_QUIT_NAME           "Back"

#elif CONFIG_KEYPAD == CREATIVE_ZEN_PAD
#define STAR_QUIT                BUTTON_BACK
#define STAR_LEFT                BUTTON_LEFT
#define STAR_RIGHT               BUTTON_RIGHT
#define STAR_UP                  BUTTON_UP
#define STAR_DOWN                BUTTON_DOWN
#define STAR_TOGGLE_CONTROL      BUTTON_SELECT
#define STAR_LEVEL_UP            BUTTON_MENU
#define STAR_LEVEL_DOWN          BUTTON_PLAYPAUSE
#define STAR_LEVEL_REPEAT        BUTTON_SHORTCUT
#define STAR_LEVEL_UP_NAME       "Menu"
#define STAR_LEVEL_DOWN_NAME     "Play/pause"
#define STAR_LEVEL_REPEAT_NAME   "Shortcut"
#define STAR_TOGGLE_CONTROL_NAME "Select"
#define STAR_QUIT_NAME           "Back"

#elif (CONFIG_KEYPAD == DX50_PAD)
#define STAR_QUIT           BUTTON_POWER
#define STAR_QUIT_NAME      "Power"

#elif CONFIG_KEYPAD == CREATIVE_ZENXFI2_PAD
#define STAR_QUIT               BUTTON_POWER
#define STAR_QUIT_NAME          "POWER"
#define STAR_TOGGLE_CONTROL     BUTTON_MENU
#define STAR_TOGGLE_CONTROL_NAME "MENU"

#elif CONFIG_KEYPAD == AGPTEK_ROCKER_PAD
#define STAR_QUIT                BUTTON_POWER
#define STAR_LEFT                BUTTON_LEFT
#define STAR_RIGHT               BUTTON_RIGHT
#define STAR_UP                  BUTTON_UP
#define STAR_DOWN                BUTTON_DOWN
#define STAR_TOGGLE_CONTROL      BUTTON_SELECT
#define STAR_LEVEL_UP            (BUTTON_VOLUP|BUTTON_UP)
#define STAR_LEVEL_DOWN          (BUTTON_VOLUP|BUTTON_DOWN)
#define STAR_LEVEL_REPEAT        (BUTTON_VOLUP|BUTTON_SELECT)
#define STAR_LEVEL_UP_NAME       "Option+Up"
#define STAR_LEVEL_DOWN_NAME     "Option+Down"
#define STAR_LEVEL_REPEAT_NAME   "Option+Play"
#define STAR_TOGGLE_CONTROL_NAME "Play"
#define STAR_QUIT_NAME           "Back"

#elif CONFIG_KEYPAD == XDUOO_X3_PAD
#define STAR_QUIT           BUTTON_POWER
#define STAR_LEFT           BUTTON_PREV
#define STAR_RIGHT          BUTTON_NEXT
#define STAR_UP             BUTTON_HOME
#define STAR_DOWN           BUTTON_OPTION
#define STAR_TOGGLE_CONTROL BUTTON_PLAY
#define STAR_LEVEL_UP      (BUTTON_PLAY | BUTTON_NEXT)
#define STAR_LEVEL_DOWN    (BUTTON_PLAY | BUTTON_PREV)
#define STAR_LEVEL_REPEAT  (BUTTON_PLAY | BUTTON_OPTION)
#define STAR_TOGGLE_CONTROL_NAME "PLAY"
#define STAR_QUIT_NAME      "POWER"
#define STAR_LEVEL_UP_NAME  "PLAY + NEXT"
#define STAR_LEVEL_DOWN_NAME "PLAY + PREV"
#define STAR_LEVEL_REPEAT_NAME "PLAY + OPTION"

#elif CONFIG_KEYPAD == XDUOO_X3II_PAD || CONFIG_KEYPAD == XDUOO_X20_PAD
#define STAR_QUIT           BUTTON_POWER
#define STAR_LEFT           BUTTON_PREV
#define STAR_RIGHT          BUTTON_NEXT
#define STAR_UP             BUTTON_HOME
#define STAR_DOWN           BUTTON_OPTION
#define STAR_TOGGLE_CONTROL BUTTON_PLAY
#define STAR_LEVEL_UP      (BUTTON_PLAY | BUTTON_NEXT)
#define STAR_LEVEL_DOWN    (BUTTON_PLAY | BUTTON_PREV)
#define STAR_LEVEL_REPEAT  (BUTTON_PLAY | BUTTON_OPTION)
#define STAR_TOGGLE_CONTROL_NAME "PLAY"
#define STAR_QUIT_NAME      "POWER"
#define STAR_LEVEL_UP_NAME  "PLAY + NEXT"
#define STAR_LEVEL_DOWN_NAME "PLAY + PREV"
#define STAR_LEVEL_REPEAT_NAME "PLAY + OPTION"

#elif CONFIG_KEYPAD == IHIFI_770_PAD || CONFIG_KEYPAD == IHIFI_800_PAD
#define STAR_QUIT           BUTTON_POWER
#define STAR_LEFT           BUTTON_HOME
#define STAR_RIGHT          BUTTON_VOL_DOWN
#define STAR_UP             BUTTON_PREV
#define STAR_DOWN           BUTTON_NEXT
#define STAR_TOGGLE_CONTROL BUTTON_PLAY
#define STAR_LEVEL_UP      (BUTTON_POWER | BUTTON_VOL_UP)
#define STAR_LEVEL_DOWN    (BUTTON_POWER | BUTTON_VOL_DOWN)
#define STAR_LEVEL_REPEAT  (BUTTON_POWER | BUTTON_HOME)
#define STAR_TOGGLE_CONTROL_NAME "PLAY"
#define STAR_QUIT_NAME      "POWER"
#define STAR_LEVEL_UP_NAME  "POWER + VOL+"
#define STAR_LEVEL_DOWN_NAME "POWER + VOL-"
#define STAR_LEVEL_REPEAT_NAME "POWER + HOME"

#elif CONFIG_KEYPAD == EROSQ_PAD
#define STAR_QUIT           BUTTON_POWER
#define STAR_LEFT           BUTTON_SCROLL_BACK
#define STAR_RIGHT          BUTTON_SCROLL_FWD
#define STAR_UP             BUTTON_PREV
#define STAR_DOWN           BUTTON_NEXT
#define STAR_TOGGLE_CONTROL BUTTON_PLAY
#define STAR_LEVEL_UP       BUTTON_VOL_UP
#define STAR_LEVEL_DOWN     BUTTON_VOL_DOWN
#define STAR_LEVEL_REPEAT   BUTTON_BACK
#define STAR_TOGGLE_CONTROL_NAME "PLAY"
#define STAR_QUIT_NAME      "POWER"
#define STAR_LEVEL_UP_NAME  "VOL UP"
#define STAR_LEVEL_DOWN_NAME "VOL DN"
#define STAR_LEVEL_REPEAT_NAME "BACK"

#elif CONFIG_KEYPAD == FIIO_M3K_PAD
#define STAR_QUIT           BUTTON_POWER
#define STAR_LEFT           BUTTON_LEFT
#define STAR_RIGHT          BUTTON_RIGHT
#define STAR_UP             BUTTON_UP
#define STAR_DOWN           BUTTON_DOWN
#define STAR_TOGGLE_CONTROL BUTTON_PLAY
#define STAR_LEVEL_UP       BUTTON_VOL_UP
#define STAR_LEVEL_DOWN     BUTTON_VOL_DOWN
#define STAR_LEVEL_REPEAT   BUTTON_BACK
#define STAR_TOGGLE_CONTROL_NAME "PLAY"
#define STAR_QUIT_NAME "POWER"
#define STAR_LEVEL_UP_NAME "VOL+"
#define STAR_LEVEL_DOWN_NAME "VOL-"
#define STAR_LEVEL_REPEAT_NAME "BACK"

#elif CONFIG_KEYPAD == SHANLING_Q1_PAD || CONFIG_KEYPAD == HIBY_R3PROII_PAD || CONFIG_KEYPAD == HIDIZS_AP80MAX_PAD
#define STAR_QUIT           BUTTON_POWER
#define STAR_QUIT_NAME      "POWER"

#elif CONFIG_KEYPAD == MA_PAD
#define STAR_QUIT           BUTTON_BACK
#define STAR_LEFT           BUTTON_LEFT
#define STAR_RIGHT          BUTTON_RIGHT
#define STAR_UP             BUTTON_UP
#define STAR_DOWN           BUTTON_DOWN
#define STAR_TOGGLE_CONTROL BUTTON_PLAY
#define STAR_LEVEL_UP       (BUTTON_MENU|BUTTON_UP)
#define STAR_LEVEL_DOWN     (BUTTON_MENU|BUTTON_DOWN)
#define STAR_LEVEL_REPEAT   BUTTON_MENU
#define STAR_TOGGLE_CONTROL_NAME "PLAY"
#define STAR_QUIT_NAME "BACK"
#define STAR_LEVEL_UP_NAME "MENU+UP"
#define STAR_LEVEL_DOWN_NAME "MENU+DOWN"
#define STAR_LEVEL_REPEAT_NAME "MENU"

#elif CONFIG_KEYPAD == RG_NANO_PAD

#define STAR_QUIT           BUTTON_START
#define STAR_LEFT           BUTTON_LEFT
#define STAR_RIGHT          BUTTON_RIGHT
#define STAR_UP             BUTTON_UP
#define STAR_DOWN           BUTTON_DOWN
#define STAR_TOGGLE_CONTROL BUTTON_A
#define STAR_LEVEL_UP       BUTTON_R
#define STAR_LEVEL_DOWN     BUTTON_L
#define STAR_LEVEL_REPEAT   BUTTON_B
#define STAR_TOGGLE_CONTROL_NAME "A"
#define STAR_QUIT_NAME      "START"
#define STAR_LEVEL_UP_NAME  "R"
#define STAR_LEVEL_DOWN_NAME "L"
#define STAR_LEVEL_REPEAT_NAME "B"

#elif CONFIG_KEYPAD == N3DS_PAD

#define STAR_QUIT           BUTTON_BACK
#define STAR_LEFT           BUTTON_LEFT
#define STAR_RIGHT          BUTTON_RIGHT
#define STAR_UP             BUTTON_UP
#define STAR_DOWN           BUTTON_DOWN
#define STAR_TOGGLE_CONTROL BUTTON_SELECT
#define STAR_LEVEL_UP       BUTTON_MENU
#define STAR_LEVEL_DOWN     BUTTON_POWER
#define STAR_LEVEL_REPEAT   BUTTON_USER
#define STAR_TOGGLE_CONTROL_NAME "Select"
#define STAR_QUIT_NAME      "B"
#define STAR_LEVEL_UP_NAME  "X"
#define STAR_LEVEL_DOWN_NAME "Start"
#define STAR_LEVEL_REPEAT_NAME "Y"

#elif CONFIG_KEYPAD == ECHO_R1_PAD

#define STAR_QUIT           BUTTON_POWER
#define STAR_LEFT           BUTTON_LEFT
#define STAR_RIGHT          BUTTON_RIGHT
#define STAR_UP             BUTTON_UP
#define STAR_DOWN           BUTTON_DOWN
#define STAR_TOGGLE_CONTROL BUTTON_A
#define STAR_LEVEL_UP       BUTTON_START
#define STAR_LEVEL_DOWN     BUTTON_SELECT
#define STAR_LEVEL_REPEAT   BUTTON_X
#define STAR_TOGGLE_CONTROL_NAME "A"
#define STAR_QUIT_NAME      "Power"
#define STAR_LEVEL_UP_NAME  "Start"
#define STAR_LEVEL_DOWN_NAME "Select"
#define STAR_LEVEL_REPEAT_NAME "X"

#elif CONFIG_KEYPAD == YP3_PAD

#define STAR_QUIT           (BUTTON_SELECT | BUTTON_REPEAT)
#define STAR_LEFT           BUTTON_LEFT
#define STAR_RIGHT          BUTTON_RIGHT
#define STAR_UP             BUTTON_UP
#define STAR_DOWN           BUTTON_DOWN
#define STAR_TOGGLE_CONTROL_PRE BUTTON_SELECT
#define STAR_TOGGLE_CONTROL (BUTTON_SELECT | BUTTON_REL)
#ifdef TS17_LARK
/* The TS17's ring and centre share one ladder, so no ring chord can be
 * pressed there: vol+ (which can be held with a ring key) takes SELECT's
 * place in chords and a tap of on/off is pause/menu. */
#define STAR_LEVEL_UP       (BUTTON_VOL_UP | BUTTON_RIGHT)
#define STAR_LEVEL_DOWN     (BUTTON_VOL_UP | BUTTON_LEFT)
#define STAR_LEVEL_REPEAT   (BUTTON_VOL_UP | BUTTON_DOWN)
#else
#define STAR_LEVEL_UP       (BUTTON_SELECT | BUTTON_RIGHT)
#define STAR_LEVEL_DOWN     (BUTTON_SELECT | BUTTON_LEFT)
#ifdef HAVE_GAME_KEYS   /* the other levels: in the menu */
#define STAR_LEVEL_REPEAT   BUTTON_PAD_B    /* Back */
#else
#define STAR_LEVEL_REPEAT   (BUTTON_SELECT | BUTTON_DOWN)
#endif
#endif
#ifdef HAVE_GAME_KEYS
#define STAR_TOGGLE_CONTROL_NAME "MENU"
#define STAR_QUIT_NAME      "Hold CENTER"
#define STAR_LEVEL_REPEAT_NAME "BACK"
#else
#define STAR_TOGGLE_CONTROL_NAME "SELECT"
#define STAR_QUIT_NAME      "Long SELECT"
#define STAR_LEVEL_UP_NAME  "SELECT + RIGHT"
#define STAR_LEVEL_DOWN_NAME "SELECT + LEFT"
#define STAR_LEVEL_REPEAT_NAME "SELECT + DOWN"
#endif

#elif CONFIG_KEYPAD == PSP_PAD

#define STAR_QUIT           BUTTON_BACK
#define STAR_LEFT           BUTTON_LEFT
#define STAR_RIGHT          BUTTON_RIGHT
#define STAR_UP             BUTTON_UP
#define STAR_DOWN           BUTTON_DOWN
#define STAR_TOGGLE_CONTROL BUTTON_SELECT
#define STAR_LEVEL_UP       BUTTON_MENU
#define STAR_LEVEL_DOWN     BUTTON_POWER
#define STAR_LEVEL_REPEAT   BUTTON_USER
#define STAR_TOGGLE_CONTROL_NAME "Select"
#define STAR_QUIT_NAME      "Cross"
#define STAR_LEVEL_UP_NAME  "Triangle"
#define STAR_LEVEL_DOWN_NAME "Start"
#define STAR_LEVEL_REPEAT_NAME "Square"

#else
#error No keymap defined!
#endif

#ifdef HAVE_TOUCHSCREEN
//#ifndef STAR_QUIT
//#define STAR_QUIT           BUTTON_TOPLEFT
//#define STAR_QUIT_NAME           "TOPLEFT"
//#endif
#ifndef STAR_LEFT
#define STAR_LEFT           BUTTON_MIDLEFT
#endif
#ifndef STAR_RIGHT
#define STAR_RIGHT          BUTTON_MIDRIGHT
#endif
#ifndef STAR_UP
#define STAR_UP             BUTTON_TOPMIDDLE
#endif
#ifndef STAR_DOWN
#define STAR_DOWN           BUTTON_BOTTOMMIDDLE
#endif
#ifndef STAR_TOGGLE_CONTROL
#define STAR_TOGGLE_CONTROL BUTTON_CENTER
#define STAR_TOGGLE_CONTROL_NAME "CENTER"
#endif
#ifndef STAR_LEVEL_UP
#define STAR_LEVEL_UP       BUTTON_TOPLEFT
#define STAR_LEVEL_UP_NAME  "TOPLEFT"
#endif
#ifndef STAR_LEVEL_DOWN
#define STAR_LEVEL_DOWN     BUTTON_BOTTOMLEFT
#define STAR_LEVEL_DOWN_NAME "BOTTOMLEFT"
#endif
#ifndef STAR_LEVEL_REPEAT
#define STAR_LEVEL_REPEAT   BUTTON_BOTTOMRIGHT
#define STAR_LEVEL_REPEAT_NAME "BOTTOMRIGHT"
#endif
#endif

#endif /* !NATIVE_TOUCH */

/* value of ball and block control */
#define STAR_CONTROL_BALL  0
#define STAR_CONTROL_BLOCK 1

/* position of the ball */
static int ball_x, ball_y;

/* position of the block */
static int block_x, block_y;

/* number of stars to get to finish the level */
static int star_count;

/* the object we control : ball or block */
static int control;

/* the current board */
static char board[STAR_HEIGHT][STAR_WIDTH];

#ifndef NATIVE_TOUCH

/* function returns because of USB? */
static bool usb_detected = false;

#include "pluginbitmaps/star_tiles.h"

#define TILE_WIDTH    BMPWIDTH_star_tiles
#define TILE_HEIGHT   (BMPHEIGHT_star_tiles/5)
#define STAR_OFFSET_X ((LCD_WIDTH - STAR_WIDTH * TILE_WIDTH) / 2)
#define STAR_OFFSET_Y ((LCD_HEIGHT - STAR_HEIGHT * TILE_HEIGHT - MAX(TILE_HEIGHT, 8)) / 2)

#define WALL  0
#define SPACE 1
#define BLOCK 2
#define STAR  3
#define BALL  4

/* char font size */
static int char_width = -1;
static int char_height = -1;

#endif /* !NATIVE_TOUCH */

/* this arrays contains a group of levels loaded into memory */
static unsigned char* levels =
"****************\n"
"*X**........o*x*\n"
"*..........o.***\n"
"*.......**o....*\n"
"*...**.o......**\n"
"**.o..o.....o..*\n"
"*.o......o**.o.*\n"
"*.....**o.....o*\n"
"****************\n"
"\n"
".*..*.*.*...*.**\n"
"*...o.........X*\n"
"...*o..*o...o...\n"
"*.*.o.....o..*.*\n"
"......*...o...*.\n"
"*....*x*..o....*\n"
"...*..*.*...*oo*\n"
"*.............*.\n"
".*..*........*..\n"
"\n"
"****************\n"
"*...........o*x*\n"
"*...**......**X*\n"
"*...*o.........*\n"
"*.o.....o**...o*\n"
"*.*o..o..o*..o**\n"
"*.**o.*o..o.o***\n"
"*o....**o......*\n"
"****************\n"
"\n"
"****************\n"
"*............*x*\n"
"*.....*........*\n"
"**o*o.o*o*o*o*o*\n"
"*.*.*o.o*.*.*.**\n"
"**o*o*o.o*o*o*o*\n"
"*.....*........*\n"
"*...*.......*X.*\n"
"****************\n"
"\n"
".**************.\n"
"*X..*...*..*...*\n"
"*..*o.*.o..o.*.*\n"
"**......*..*...*\n"
"*o.*o*........**\n"
"**.....*.o.*...*\n"
"*o*..*.*.*...*x*\n"
"*...*....o*..*o*\n"
".**************.\n"
"\n"
"....************\n"
"...*...o...*o.o*\n"
"..*....o....*.**\n"
".*.....o.......*\n"
"*X.....o.......*\n"
"**.....o..*...**\n"
"*......o....*..*\n"
"*x.*...o..**o..*\n"
"****************\n"
"\n"
"****************\n"
"*..............*\n"
".**.***..*o.**o*\n"
".*o..*o.*.*.*.*.\n"
"..*..*..***.**..\n"
".**..*..*o*.*o**\n"
"*..............*\n"
"*..X*o....x..*o*\n"
"****************\n"
"\n"
"***************.\n"
"*..o**.........*\n"
"*..*o..**.o....*\n"
"*..o**.*.*o....*\n"
"**.....**..*o*.*\n"
"**.*.......o*o.*\n"
"*oxo*...o..*X*.*\n"
"**.............*\n"
".***************\n"
"\n"
"..*.***********.\n"
".*o*o......*..X*\n"
"*o.o*....o....*.\n"
".*.*..o**..o*..*\n"
"*..*o.*oxo....o*\n"
"*.....o**.....*.\n"
"*o*o.........*..\n"
"*...........*...\n"
".***********....\n"
"\n"
"....***********.\n"
"*****.o........*\n"
"*...x.***o.o*.o*\n"
"*.o...*o.*o...*.\n"
"*.....*..o..*.o*\n"
"*o*o..*.o*..*X*.\n"
".*o...***..***..\n"
"*.........*.*.*.\n"
".*********..*..*\n"
"\n"
"****************\n"
"*......*......X*\n"
"*..*oo.....oo.**\n"
"**...o...**...o*\n"
"*o....*o*oo..***\n"
"**.**....**....*\n"
"*o..o*.o....x.o*\n"
"**o***....*...**\n"
"***************.\n"
"\n"
"**.....**..****.\n"
"*X*****o.***.o**\n"
"*....oo.....o..*\n"
"*.**..**o..*o*.*\n"
"*.*.o.*.*o.**..*\n"
"*.**..**...*x*.*\n"
"*.....o........*\n"
"*........o.....*\n"
"****************\n"
"\n"
".**************.\n"
"*.X*........o.**\n"
"*.*...*o...o**.*\n"
"*.......o....*.*\n"
"*.o..........*o*\n"
"*.*......o.....*\n"
"**......o.o..*o*\n"
"*x..*....o.*.*.*\n"
".**************.\n"
"\n"
"****************\n"
"*o*o........o*o*\n"
"*.o*X......**..*\n"
"*.x........o...*\n"
"*........o*....*\n"
"*......o.......*\n"
"*.o*........*..*\n"
"*o*o........o*o*\n"
"****************\n"
"\n"
".******.********\n"
"*.....o*.....o.*\n"
"*.*.o.*..*...o.*\n"
"*..X*...*oo.*o.*\n"
".*.*...*.o..x*.*\n"
"*o.......*..*o.*\n"
".*......o.....*.\n"
"*o............o*\n"
"****************\n"
"\n"
"****************\n"
"**.x*o.o......o*\n"
"*o.Xo*o.......**\n"
"**.***........**\n"
"**.....o*o*....*\n"
"*oo.......o*o..*\n"
"**.o....****o..*\n"
"**o*..*........*\n"
"****************\n"
"\n"
"****************\n"
"*.o*........*X.*\n"
"*.*..o*oo*o..*.*\n"
"*....*o**o*.o..*\n"
"*.o*.......o*..*\n"
"*..o*o....o*...*\n"
"*.*..*.**o*..*.*\n"
"*....o.*o...x..*\n"
"****************\n"
"\n"
"****************\n"
"*.o....o..x*...*\n"
"*..*o*o...*o...*\n"
"*...*o*....*o..*\n"
"*...o..*...o*o.*\n"
"*.*o*...*.o*...*\n"
"*.o*o.*.o.*....*\n"
"*o*X..*.....*..*\n"
"****************\n"
"\n"
"****************\n"
"*o...**.....**o*\n"
"*.*..*......*o.*\n"
"*.o*...o**..o..*\n"
"*.*....*o......*\n"
"*....*...o*....*\n"
"*.**.o*.**o..*x*\n"
"*.o*.*o.....**X*\n"
"****************\n"
"\n"
"****************\n"
"*...o*o........*\n"
"**o..o*.**o...**\n"
"*.*.*.o...*..*.*\n"
"*.x.*..**..*.Xo*\n"
"*.*..*...o.*.*.*\n"
"**...o**.*o..o**\n"
"*........o*o...*\n"
"****************";

/**
 * Set the board up for a level.
 */
static void star_parse_level(int current_level)
{
    int x, y;
    const unsigned char *ptr_tab = levels + current_level * STAR_LEVEL_SIZE;

    control = STAR_CONTROL_BALL;
    star_count = 0;

    for (y = 0 ; y < STAR_HEIGHT ; y++)
    {
        for (x = 0 ; x < STAR_WIDTH ; x++)
        {
            board[y][x] = *ptr_tab;
            switch (*ptr_tab)
            {
                case STAR_STAR:
                    star_count++;
                    break;

                case STAR_BALL:
                    ball_x = x;
                    ball_y = y;
                    break;

                case STAR_BLOCK:
                    block_x = x;
                    block_y = y;
                    break;
            }
            ptr_tab++;
        }
        ptr_tab++;
    }
}

/**
 * Move what is controlled by one tile, taking a star that is there.
 * Returns false if something is in the way; the board's edge is.
 */
static bool star_step(int move_x, int move_y)
{
    bool is_ball = control == STAR_CONTROL_BALL;
    int *x = is_ball ? &ball_x : &block_x;
    int *y = is_ball ? &ball_y : &block_y;
    int next_x = *x + move_x, next_y = *y + move_y;

    if (next_x < 0 || next_x >= STAR_WIDTH ||
        next_y < 0 || next_y >= STAR_HEIGHT)
        return false;

    char next = board[next_y][next_x];
    if (next != STAR_VOID && !(is_ball && next == STAR_STAR))
        return false;
    if (next == STAR_STAR)
        star_count--;

    board[*y][*x] = STAR_VOID;
    *x = next_x;
    *y = next_y;
    board[*y][*x] = is_ball ? STAR_BALL : STAR_BLOCK;
    return true;
}

#ifndef NATIVE_TOUCH

/**
 * Do a pretty transition from one level to another.
 */
static void star_transition_update(void)
{
    const int center_x = LCD_WIDTH / 2;
    const int center_y = LCD_HEIGHT / 2;
    int x = 0;
    int y = 0;
#if LCD_WIDTH >= LCD_HEIGHT
#if defined(IPOD_VIDEO)
    const int step = 4;
#else
    const int step = 1;
#endif
    const int lcd_demi_width = LCD_WIDTH / 2;
    int var_y = 0;

    for (; x < lcd_demi_width ; x+=step)
    {
        var_y += LCD_HEIGHT;
        if (var_y > LCD_WIDTH)
        {
            var_y -= LCD_WIDTH;
            y+=step;
        }
        if( x )
        {
            rb->lcd_update_rect(center_x - x, center_y - y, x*2, step);
            rb->lcd_update_rect(center_x - x, center_y + y - step, x*2, step);
        }
        if( y )
        {
            rb->lcd_update_rect(center_x - x, center_y - y, step, y*2);
            rb->lcd_update_rect(center_x + x - step, center_y - y, step, y*2);
        }
        STAR_SLEEP
    }
#else
    int lcd_demi_height = LCD_HEIGHT / 2;
    int var_x = 0;

    for (; y < lcd_demi_height ; y++)
    {
        var_x += LCD_WIDTH;
        if (var_x > LCD_HEIGHT)
        {
            var_x -= LCD_HEIGHT;
            x++;
        }
        if( x )
        {
            rb->lcd_update_rect(center_x - x, center_y - y, x * 2, 1);
            rb->lcd_update_rect(center_x - x, center_y + y - 1, x * 2, 1);
        }
        if( y )
        {
            rb->lcd_update_rect(center_x - x, center_y - y, 1, y * 2);
            rb->lcd_update_rect(center_x + x - 1, center_y - y, 1, y * 2);
        }
        STAR_SLEEP
    }
#endif
    rb->lcd_update();
}

/**
 * Display information board of the current level.
 */
static void star_display_board_info(int current_level)
{
    int label_pos_y, tile_pos_y;

    if (TILE_HEIGHT > char_height)
    {
        tile_pos_y = LCD_HEIGHT - TILE_HEIGHT;
        label_pos_y = tile_pos_y + (TILE_HEIGHT - char_height) / 2;
    }
    else
    {
        label_pos_y = LCD_HEIGHT - char_height;
        tile_pos_y = label_pos_y + (char_height - TILE_HEIGHT) / 2;
    }

    rb->lcd_putsxyf(STAR_OFFSET_X, label_pos_y, "L:%02d", current_level + 1);
    rb->lcd_putsxyf(LCD_WIDTH/2 - 2 * char_width, label_pos_y, "S:%02d",
                  star_count);
    rb->lcd_putsxy(STAR_OFFSET_X + (STAR_WIDTH-1) * TILE_WIDTH - 2 * char_width,
                   label_pos_y, "C:");

    rb->lcd_bitmap_part(star_tiles, 0, control == STAR_CONTROL_BALL ?
                        BALL*TILE_HEIGHT : BLOCK*TILE_HEIGHT,
                        STRIDE( SCREEN_MAIN,
                                BMPWIDTH_star_tiles, BMPHEIGHT_star_tiles),
                        STAR_OFFSET_X + (STAR_WIDTH-1) * TILE_WIDTH,
                        tile_pos_y, TILE_WIDTH, TILE_HEIGHT);

    rb->lcd_update_rect(0, MIN(label_pos_y, tile_pos_y), LCD_WIDTH,
                        MAX(TILE_HEIGHT, char_height));
}


/**
 * Load a level into board array.
 */
static int star_load_level(int current_level)
{
    int x, y;

    if (current_level < 0)
        current_level = 0;
    else if (current_level > STAR_LEVEL_COUNT-1)
        current_level = STAR_LEVEL_COUNT-1;


    star_parse_level(current_level);

    rb->lcd_clear_display();

    for (y = 0 ; y < STAR_HEIGHT ; y++)
    {
        for (x = 0 ; x < STAR_WIDTH ; x++)
        {
            switch (board[y][x])
            {
#   define DRAW_TILE( a )                                   \
    rb->lcd_bitmap_part( star_tiles, 0,                     \
                         a*TILE_HEIGHT,                     \
                         STRIDE(    SCREEN_MAIN,            \
                                    BMPWIDTH_star_tiles,    \
                                    BMPHEIGHT_star_tiles),  \
                         STAR_OFFSET_X + x * TILE_WIDTH,    \
                         STAR_OFFSET_Y + y * TILE_HEIGHT,   \
                         TILE_WIDTH, TILE_HEIGHT);

                case STAR_VOID:
                    DRAW_TILE( SPACE );
                    break;

                case STAR_WALL:
                    DRAW_TILE( WALL );
                    break;

                case STAR_STAR:
                    DRAW_TILE( STAR );
                    break;

                case STAR_BALL:
                    DRAW_TILE( BALL );
                    break;

                case STAR_BLOCK:
                    DRAW_TILE( BLOCK );
                    break;
            }
        }
    }
    star_display_board_info(current_level);
    star_transition_update();
    return 1;
}

static void star_animate_tile(int tile_no, int start_x, int start_y,
                              int delta_x, int delta_y)
{
    int i;

    if (delta_x != 0) /* horizontal */
    {
        for (i = 1 ; i <= TILE_WIDTH ; i++)
        {
            STAR_SLEEP
            rb->lcd_bitmap_part(star_tiles, 0, SPACE * TILE_HEIGHT,
                        STRIDE( SCREEN_MAIN,
                                BMPWIDTH_star_tiles, BMPHEIGHT_star_tiles),
                        start_x, start_y, TILE_WIDTH, TILE_HEIGHT);
            rb->lcd_bitmap_part(star_tiles, 0, tile_no * TILE_HEIGHT,
                        STRIDE( SCREEN_MAIN,
                                BMPWIDTH_star_tiles, BMPHEIGHT_star_tiles),
                        start_x + delta_x * i, start_y, TILE_WIDTH, TILE_HEIGHT);
            rb->lcd_update_rect(start_x + delta_x * i - (delta_x>0?1:0),
                                start_y, TILE_WIDTH + 1, TILE_HEIGHT);
        }
    }
    else /* vertical */
    {
        for (i = 1 ; i <= TILE_HEIGHT ; i++)
        {
            STAR_SLEEP
            rb->lcd_bitmap_part(star_tiles, 0, SPACE * TILE_HEIGHT,
                        STRIDE( SCREEN_MAIN,
                                BMPWIDTH_star_tiles, BMPHEIGHT_star_tiles),
                        start_x, start_y, TILE_WIDTH, TILE_HEIGHT);
            rb->lcd_bitmap_part(star_tiles, 0, tile_no * TILE_HEIGHT,
                        STRIDE( SCREEN_MAIN,
                                BMPWIDTH_star_tiles, BMPHEIGHT_star_tiles),
                        start_x, start_y + delta_y * i, TILE_WIDTH, TILE_HEIGHT);
            rb->lcd_update_rect(start_x, start_y + delta_y * i - (delta_y>0?1:0),
                                TILE_WIDTH, TILE_HEIGHT + 1);
        }
    }
}

/**
 * Run the game.
 */
static int star_run_game(int current_level)
{
    int move_x = 0;
    int move_y = 0;
    int key;
#if defined(STAR_LEVEL_DOWN_PRE) || \
    defined(STAR_LEVEL_UP_PRE) || \
    defined(STAR_TOGGLE_CONTROL_PRE)
    int lastkey = BUTTON_NONE;
#endif

    if (!star_load_level(current_level))
        return 0;

    while (true)
    {
        move_x = 0;
        move_y = 0;

        while ((move_x == 0) && (move_y == 0))
        {
            key = rb->button_get(true);
            switch (key)
            {
#ifdef STAR_RC_QUIT
                case STAR_RC_QUIT:
#endif
#ifdef HAVE_PAD_BUTTONS
                case BUTTON_PAD_MENU:
                case BUTTON_PAD_HOME:
#endif
                case STAR_QUIT:
                    return -1;

                case STAR_LEFT:
                    move_x = -1;
                    break;

                case STAR_RIGHT:
                    move_x = 1;
                    break;

                case STAR_UP:
                    move_y = -1;
                    break;

                case STAR_DOWN:
                    move_y = 1;
                    break;

                case STAR_LEVEL_DOWN:
#ifdef STAR_LEVEL_DOWN_PRE
                    if (lastkey != STAR_LEVEL_DOWN_PRE)
                        break;
#endif
#ifdef HAVE_PAD_BUTTONS
                case BUTTON_PAD_L1:
#endif
                    if (current_level > 0)
                    {
                        current_level--;
                        star_load_level(current_level);
                    }
                    break;

#ifdef HAVE_PAD_BUTTONS
                case BUTTON_PAD_Y:
#endif
                case STAR_LEVEL_REPEAT:
                    star_load_level(current_level);
                    break;

                case STAR_LEVEL_UP:
#ifdef STAR_LEVEL_UP_PRE
                    if (lastkey != STAR_LEVEL_UP_PRE)
                        break;
#endif
#ifdef HAVE_PAD_BUTTONS
                case BUTTON_PAD_R1:
#endif
                    if (current_level < STAR_LEVEL_COUNT - 1)
                    {
                        current_level++;
                        star_load_level(current_level);
                    }
                    break;

                case STAR_TOGGLE_CONTROL:
#ifdef STAR_TOGGLE_CONTROL_PRE
                    if (lastkey != STAR_TOGGLE_CONTROL_PRE)
                        break;
#endif
#ifdef HAVE_PAD_BUTTONS
                case BUTTON_PAD_A:
#endif
#ifdef STAR_TOGGLE_CONTROL2
                case STAR_TOGGLE_CONTROL2:
#endif
                    if (control == STAR_CONTROL_BALL)
                        control = STAR_CONTROL_BLOCK;
                    else
                        control = STAR_CONTROL_BALL;
                    star_display_board_info(current_level);
                    break;

                default:
                    if (rb->default_event_handler(key) == SYS_USB_CONNECTED)
                    {
                        usb_detected = true;
                        return 0;
                    }
                    break;
            }
#if defined(STAR_LEVEL_DOWN_PRE) || \
    defined(STAR_LEVEL_UP_PRE) || \
    defined(STAR_TOGGLE_CONTROL_PRE)
            if (key != BUTTON_NONE)
                lastkey = key;
#endif
        }

        bool is_ball = control == STAR_CONTROL_BALL;
        int x = is_ball ? ball_x : block_x;
        int y = is_ball ? ball_y : block_y;
        int stars_before = star_count;

        while (star_step(move_x, move_y))
        {
            star_animate_tile(is_ball ? BALL : BLOCK,
                              STAR_OFFSET_X + x * TILE_WIDTH,
                              STAR_OFFSET_Y + y * TILE_HEIGHT,
                              move_x, move_y);
            x += move_x;
            y += move_y;

            if (star_count != stars_before)
            {
                stars_before = star_count;
                star_display_board_info(current_level);
            }
        }

        if (star_count == 0)
        {
            current_level++;
            if (current_level == STAR_LEVEL_COUNT)
            {
                rb->lcd_clear_display();
                rb->splash(HZ*2, "Congratulations!");
                rb->lcd_update();

                /* There is no such level as STAR_LEVEL_COUNT so it can't be the
                 * current_level */
                current_level--;
                return 1;
            }
            star_load_level(current_level);
        }
    }
}

/**
 * Display help text.
 */
static bool star_help(void)
{
    static char* help_text[] = {
        "Star", "", "Aim", "",
        "Take", "all", "the", "stars", "to", "go", "to", "the", "next", "level.",
        "You", "can", "toggle", "control", "with", "the", "block", "to", "use",
        "it", "as", "a", "mobile", "wall.", "The", "block", "cannot", "take",
        "stars.", "", "",
        "Controls", "",
        STAR_TOGGLE_CONTROL_NAME":", "Toggle", "control", "",
        STAR_QUIT_NAME":", "Exit", "",
#ifdef HAVE_GAME_KEYS
        STAR_LEVEL_REPEAT_NAME":", "Reset", "level"
#else
        STAR_LEVEL_DOWN_NAME":", "Prev.", "level", "",
        STAR_LEVEL_REPEAT_NAME":", "Reset", "level", "",
        STAR_LEVEL_UP_NAME":", "Next", "level"
#endif
    };
    static struct style_text formation[]={
        { 0, TEXT_CENTER|TEXT_UNDERLINE },
        { 2, C_RED },
        { 35, C_RED },
        LAST_STYLE_ITEM
    };
#if LCD_DEPTH > 1 && !defined(HAVE_LCD_COLOR)
    rb->lcd_set_background(LCD_WHITE);
    rb->lcd_set_foreground(LCD_BLACK);
#endif
    if (display_text(ARRAYLEN(help_text), help_text, formation, NULL, true))
        return true;
#if LCD_DEPTH > 1 && !defined(HAVE_LCD_COLOR)
    rb->lcd_set_background(LCD_BLACK);
    rb->lcd_set_foreground(LCD_WHITE);
#endif
    return false;
}

/**
 * Display the choice menu.
 */
static int star_menu(void)
{
    int selection, level=1;
    bool menu_quit = false;

    MENUITEM_STRINGLIST(menu, "Star", NULL,
                        "Start Game","Choose Level",
                        "Help", "Playback Control", "Quit");

    while(!menu_quit)
    {
        switch(plugin_do_menu(&menu, &selection, NULL, false))
        {
            case 0:
                /* use system font and get the size of char */
                rb->lcd_setfont(FONT_SYSFIXED);
                rb->lcd_getstringsize("a", &char_width, &char_height);
                star_run_game(level-1);
                rb->lcd_setfont(FONT_UI);
                break;
            case 1:
                rb->set_int("Level", "", UNIT_INT, &level,
                            NULL, 1, 1, STAR_LEVEL_COUNT, NULL );
                break;
            case 2:
                if(star_help())
                    usb_detected = true;
                break;
            case 3:
                playback_control(NULL);
                break;
#ifdef PLUGIN_MENU_BACK
            case GO_TO_PREVIOUS:    /* Back (the key, the theme's, the
                                     * swipe): as Quit */
#endif
            case 4:
                menu_quit = true;
                break;
        }
        if(usb_detected)
            return PLUGIN_USB_CONNECTED;
    }

    return PLUGIN_OK;
}

/**
 * Main entry point
 */
enum plugin_status plugin_start(const void* parameter)
{
    (void)parameter;

#if LCD_DEPTH > 1
    rb->lcd_set_backdrop(NULL);
    rb->lcd_set_background( LCD_BLACK );
    rb->lcd_set_foreground( LCD_WHITE );
#endif

    /* display choice menu */
    return star_menu();
}

#else /* NATIVE_TOUCH */

enum { ID_LEVEL = 1, ID_SWITCH, ID_RESTART };

enum {
    CHECK_HZ = 25,                      /* has it stopped? */
    TICKS_PER_TILE = MAX(HZ / 30, 1),
    SWIPE = 16,                         /* pixels */
    NEAR_MISS = 22,                     /* a finger's width off a piece */
    SIDE_GAP = 6,                       /* between the buttons and the board */
};

#define WALL_COLOR  0x5C7185
#define BALL_COLOR  0xD94F3D
#define BLOCK_COLOR 0x2F9E8F
#define STAR_COLOR  0xE9A81E
#define SHINE_COLOR 0xFFFFFF

/* For players with few colours at a time */
static void share_colors(void)
{
    static const ui_color colors[] = {
        WALL_COLOR, BALL_COLOR, BLOCK_COLOR, STAR_COLOR, SHINE_COLOR,
    };

    ui_use_colors(colors, ARRAYLEN(colors));
}

struct direction { int x, y; };         /* on the screen */

static int current_level;
static bool all_done;

/* What moves is at its end on the board; it is drawn on the way there */
static struct ui_anim slide;            /* pixels still to go */
static struct direction slide_direction;
static unsigned stars_taken;            /* bit i: i tiles before the end */
static struct direction next_move;      /* asked for during the slide */
static bool is_swiping;

/* ---- the layout ---- */

struct layout {
    struct rect side, board;
    int tile;
};

/* The board stands on its side, so that its tiles are larger: a level's row
 * is a column of the screen */
static struct layout make_layout(void)
{
    struct rect area = ui_screen_area();
    struct layout layout;

    layout.tile = MIN((area.h - 4) / STAR_WIDTH,
                      (LCD_WIDTH - 4 - ui_metrics.target - SIDE_GAP -
                       ui_metrics.margin) / STAR_HEIGHT);
    int width = layout.tile * STAR_HEIGHT, height = layout.tile * STAR_WIDTH;
    layout.board = (struct rect){ LCD_WIDTH - 4 - width,
                                  area.h - height, width, height };
    area.y = 4;
    area.h -= 4;
    layout.side = area;
    layout.side.w = layout.board.x - SIDE_GAP - area.x;
    return layout;
}

static struct rect tile_rect(const struct layout *layout, int x, int y)
{
    return (struct rect){ layout->board.x + y * layout->tile,
                          layout->board.y + x * layout->tile,
                          layout->tile, layout->tile };
}

static struct rect controlled_tile(const struct layout *layout)
{
    return control == STAR_CONTROL_BALL ? tile_rect(layout, ball_x, ball_y)
                                        : tile_rect(layout, block_x, block_y);
}

/* ---- drawing ---- */

static void draw_star(struct rect r)
{
    static const struct ui_stroke points[] = {
        { 50, 52, 50, 22 }, { 50, 52, 78, 43 }, { 50, 52, 67, 76 },
        { 50, 52, 33, 76 }, { 50, 52, 22, 43 },
    };

    ui_strokes(r, points, ARRAYLEN(points), MAX(r.w / 4, 2), STAR_COLOR);
    ui_circle(rect_mid_x(r), rect_mid_y(r), r.w / 4, STAR_COLOR);
}

static void draw_ball(struct rect r)
{
    int x = UI_SUBPIXELS(r.x) + UI_SUBPIXELS(r.w) / 2;
    int y = UI_SUBPIXELS(r.y) + UI_SUBPIXELS(r.h) / 2;
    int radius = UI_SUBPIXELS(r.w) * 42 / 100;

    ui_circle_sub(x, y, radius, BALL_COLOR, 255);
    ui_circle_sub(x - radius / 3, y - radius / 3, radius / 4, SHINE_COLOR,
                  200);
}

static void draw_block(struct rect r)
{
    r = rect_inset(r, r.w / 12, r.w / 12);
    ui_fill_round(r, r.w / 5, BLOCK_COLOR);
    ui_outline_round(rect_inset(r, r.w / 6, r.w / 6), r.w / 8, 2,
                     ui_mix(BLOCK_COLOR, SHINE_COLOR, 60));
}

static void draw_tile(const struct layout *layout, int x, int y)
{
    struct rect r = tile_rect(layout, x, y);

    if (!ui_visible(r))
        return;
    if (board[y][x] == STAR_WALL)
        ui_fill_round(rect_inset(r, 1, 1), r.w / 6, WALL_COLOR);
    else if (board[y][x] == STAR_STAR)
        draw_star(r);
}

/* Stars that the ball has yet to reach */
static void draw_stars_ahead(const struct layout *layout, int pixels_to_go)
{
    struct rect end = controlled_tile(layout);

    for (int i = 0; pixels_to_go > i * layout->tile; i++)
        if (stars_taken & (1u << i))
            draw_star(rect_offset(end, -slide_direction.x * i * layout->tile,
                                  -slide_direction.y * i * layout->tile));
}

static void draw_piece(const struct layout *layout, int which)
{
    bool is_ball = which == STAR_CONTROL_BALL;
    struct rect r = is_ball ? tile_rect(layout, ball_x, ball_y)
                            : tile_rect(layout, block_x, block_y);

    if (which == control) {
        int to_go = ui_anim_value(&slide);
        r = rect_offset(r, -slide_direction.x * to_go,
                        -slide_direction.y * to_go);
        ui_fill_round(rect_inset(r, -2, -2), r.w / 3, ui_colors.accent);
        ui_fill_round(r, r.w / 4, ui_colors.background);
    }
    if (is_ball)
        draw_ball(r);
    else
        draw_block(r);
}

/* The tiles between where the slide began and its end */
static struct rect slide_path(const struct layout *layout)
{
    struct rect end = controlled_tile(layout);
    struct rect start = rect_offset(end, -slide_direction.x * slide.from,
                                    -slide_direction.y * slide.from);

    return rect_inset(rect_union(start, end), -2, -2);
}

static void draw_board(const struct layout *layout)
{
    ui_fill(layout->board, ui_colors.surface);
    for (int y = 0; y < STAR_HEIGHT; y++)
        for (int x = 0; x < STAR_WIDTH; x++)
            draw_tile(layout, x, y);

    draw_stars_ahead(layout, ui_anim_value(&slide));
    draw_piece(layout, control == STAR_CONTROL_BALL ? STAR_CONTROL_BLOCK
                                                    : STAR_CONTROL_BALL);
    draw_piece(layout, control);
    if (ui_anim_running(&slide))
        ui_animate(slide_path(layout));
}

/* A label over a number */
static void draw_count(struct rect r, const char *label, int count)
{
    char digits[4];

    rb->snprintf(digits, sizeof(digits), "%d", count);
    ui_text(rect_cut_top(&r, MIN(ui_metrics.text, r.h / 2)), label,
            ui_colors.text_dim, UI_CENTER);
    ui_digits(rect_centered(r, r.w, r.h - 4), digits, ui_colors.text,
              UI_CENTER);
}

/* Changes what is controlled, as a tap on the piece does, and shows it */
static void draw_switch(struct rect r)
{
    int side = r.h - 16;

    ui_card(r, ID_SWITCH);
    r = rect_centered(r, side, side);
    if (control == STAR_CONTROL_BALL)
        draw_ball(r);
    else
        draw_block(r);
}

static void draw_side(struct rect side)
{
    enum { PARTS = 6 };
    struct rect part[PARTS];

    for (int i = 0; i < PARTS; i++)
        part[i] = rect_row(side, i, PARTS, ui_metrics.gap);
    ui_icon_button(part[0], UI_ICON_BACK, UI_SECONDARY, UI_ID_BACK);
    ui_icon_button(part[1], UI_ICON_MORE, UI_SECONDARY, UI_ID_MENU);
    ui_card(part[2], ID_LEVEL);
    draw_count(part[2], ui_tr(STAR_LABEL_LEVEL), current_level + 1);
    draw_count(part[3], ui_tr(STAR_LABEL_STARS), star_count);
    draw_switch(part[4]);
    ui_button(part[5], ui_tr(STAR_RETRY), UI_SECONDARY, ID_RESTART);
}

static void game_draw(void)
{
    struct layout layout = make_layout();

    draw_side(layout.side);
    if (all_done)
        ui_message(layout.board, UI_ICON_STAR, ui_tr(STAR_CONGRATULATIONS),
                   ui_tr(STAR_ALL_SOLVED));
    else
        draw_board(&layout);
}

/* ---- playing ---- */

static void start_level(int level)
{
    current_level = level;
    star_parse_level(level);
    all_done = false;
    slide = (struct ui_anim){ .duration = 0 };
    stars_taken = 0;
    next_move = (struct direction){ 0, 0 };
    ui_set_tick_rate(0);
    ui_redraw();
}

static void move(struct direction direction)
{
    struct layout layout = make_layout();
    int tiles = 0;

    if (ui_anim_running(&slide)) {
        next_move = direction;
        return;
    }
    stars_taken = 0;
    while (true) {
        int stars_before = star_count;
        /* the board stands on its side */
        if (!star_step(direction.y, direction.x))
            break;
        stars_taken = stars_taken << 1 | (star_count < stars_before);
        tiles++;
    }
    slide_direction = direction;
    ui_anim_start(&slide, tiles * layout.tile, 0, tiles * TICKS_PER_TILE,
                  UI_EASE_LINEAR);
    ui_redraw_rect(slide_path(&layout));
    if (stars_taken)
        ui_redraw_rect(layout.side);
    if (tiles)
        ui_set_tick_rate(CHECK_HZ);
}

/* Only during a slide */
static void game_tick(void)
{
    if (ui_anim_running(&slide))
        return;
    ui_set_tick_rate(0);
    if (star_count == 0) {
        if (current_level + 1 < STAR_LEVEL_COUNT)
            start_level(current_level + 1);
        else {
            all_done = true;
            ui_redraw();
        }
    } else if (next_move.x || next_move.y) {
        struct direction direction = next_move;
        next_move = (struct direction){ 0, 0 };
        move(direction);
    }
}

static void select_piece(int which)
{
    struct layout layout = make_layout();

    if (which == control || ui_anim_running(&slide))
        return;
    slide.from = slide.to = 0;
    ui_redraw_rect(slide_path(&layout));
    control = which;
    ui_redraw_rect(slide_path(&layout));
    ui_redraw_rect(layout.side);
}

static struct direction direction_of(int dx, int dy)
{
    if (abs(dx) > abs(dy))
        return (struct direction){ dx > 0 ? 1 : -1, 0 };
    return (struct direction){ 0, dy > 0 ? 1 : -1 };
}

/* How far the point is from the middle of r, along the longer way */
static int distance(struct rect r, int x, int y)
{
    return MAX(abs(x - rect_mid_x(r)), abs(y - rect_mid_y(r)));
}

/* On or beside the other piece: control that one. Elsewhere: this one goes
 * that way. */
static void tap(int x, int y)
{
    struct layout layout = make_layout();
    int other = control == STAR_CONTROL_BALL ? STAR_CONTROL_BLOCK
                                             : STAR_CONTROL_BALL;
    struct rect controlled = controlled_tile(&layout);
    struct rect waiting = other == STAR_CONTROL_BALL
                          ? tile_rect(&layout, ball_x, ball_y)
                          : tile_rect(&layout, block_x, block_y);
    int to_waiting = distance(waiting, x, y);

    if (all_done)
        start_level(0);
    else if (to_waiting < NEAR_MISS &&
             to_waiting < distance(controlled, x, y))
        select_piece(other);
    else if (!rect_contains(controlled, x, y))
        move(direction_of(x - rect_mid_x(controlled),
                          y - rect_mid_y(controlled)));
}

static void swipe(const struct ui_event *event)
{
    int dx = event->x - event->start_x, dy = event->y - event->start_y;

    if (!is_swiping || MAX(abs(dx), abs(dy)) < SWIPE)
        return;
    is_swiping = false;                 /* one move for each */
    if (!all_done)
        move(direction_of(dx, dy));
}

static void choose_level(void)
{
    static char names[STAR_LEVEL_COUNT][28];
    const char *options[STAR_LEVEL_COUNT];

    for (int i = 0; i < STAR_LEVEL_COUNT; i++) {
        rb->snprintf(names[i], sizeof(names[i]), ui_tr(STAR_LEVEL_NUMBER),
                     i + 1);
        options[i] = names[i];
    }
    int chosen = ui_choose(ui_tr(STAR_CHOOSE_LEVEL), options,
                           STAR_LEVEL_COUNT, current_level);
    if (chosen >= 0)
        start_level(chosen);
}

static void open_menu(void)
{
    const char *const entries[] = {
        ui_tr(STAR_RESTART_LEVEL), ui_tr(STAR_CHOOSE_LEVEL),
    };
    const struct ui_app_menu menu = {
        .title = "Star", .entries = entries, .count = ARRAYLEN(entries),
        .help = ui_tr(STAR_HELP), .about = ui_tr(STAR_ABOUT),
    };

    switch (ui_app_menu(&menu)) {
    case 0:
        start_level(current_level);
        break;
    case 1:
        choose_level();
        break;
    }
}

static void activate(int id)
{
    if (id == ID_LEVEL)
        choose_level();
    else if (id == ID_RESTART)
        start_level(current_level);
    else
        select_piece(control == STAR_CONTROL_BALL ? STAR_CONTROL_BLOCK
                                                  : STAR_CONTROL_BALL);
}

static bool game_event(const struct ui_event *event)
{
    switch (event->type) {
    case UI_TOUCH_DOWN:
        is_swiping = !event->target;
        return false;
    case UI_TOUCH_DRAG:
        swipe(event);
        return false;                   /* move() says what to draw */
    case UI_TOUCH_TAP:
        tap(event->x, event->y);
        return false;
    case UI_ACTIVATE:
        activate(event->target);
        return true;
    case UI_KEY_MENU:
        open_menu();
        return true;
    /* a game controller */
    case UI_KEY_UP:
        move((struct direction){ 0, -1 });
        return true;
    case UI_KEY_DOWN:
        move((struct direction){ 0, 1 });
        return true;
    case UI_KEY_LEFT:
        move((struct direction){ -1, 0 });
        return true;
    case UI_KEY_RIGHT:
        move((struct direction){ 1, 0 });
        return true;
    case UI_KEY_SELECT:
        activate(ID_SWITCH);
        return true;
    default:
        return false;
    }
}

static const struct ui_screen game_screen = {
    .name = "game", .enter = share_colors, .draw = game_draw, .event = game_event,
    .tick = game_tick,
};

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_app star = {
        .name = "star", .first = &game_screen, .texts = &star_texts,
    };

    (void)parameter;
    star_parse_level(0);
    return ui_run(&star);
}

#endif /* NATIVE_TOUCH */
