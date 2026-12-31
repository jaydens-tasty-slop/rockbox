/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2004-2006 Antoine Cellerier <dionoea -at- videolan -dot- org>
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

/* Touch players with the plugin UI library (below) */
#if defined(HAVE_TOUCHSCREEN) && defined(HAVE_MODERN_PLUGINS)
#define NATIVE_TOUCH
#include "lib/ui/ui.h"
#include "plugintexts/minesweeper.h"
#include "plugintexts/minesweeper_english.h"
#include "lib/ui/ui_saved.h"
#else
#include "lib/playback_control.h"
#endif

#ifndef NATIVE_TOUCH
/* what the minesweeper() function can return */
enum minesweeper_status {
    MINESWEEPER_WIN,
    MINESWEEPER_LOSE,
    MINESWEEPER_QUIT,
    MINESWEEPER_USB
};

/* variable button definitions */
#if (CONFIG_KEYPAD == IRIVER_H100_PAD) || \
    (CONFIG_KEYPAD == IRIVER_H300_PAD)
#   define MINESWP_LEFT     BUTTON_LEFT
#   define MINESWP_RIGHT    BUTTON_RIGHT
#   define MINESWP_UP       BUTTON_UP
#   define MINESWP_DOWN     BUTTON_DOWN
#   define MINESWP_QUIT     BUTTON_OFF
#   define MINESWP_TOGGLE   BUTTON_ON
#   define MINESWP_TOGGLE2  BUTTON_REC
#   define MINESWP_DISCOVER BUTTON_SELECT
#   define MINESWP_INFO     BUTTON_MODE

#   define MINESWP_RC_QUIT  BUTTON_RC_STOP

#elif (CONFIG_KEYPAD == IPOD_4G_PAD) || \
      (CONFIG_KEYPAD == IPOD_3G_PAD) || \
      (CONFIG_KEYPAD == IPOD_1G2G_PAD)
#   define MINESWP_SCROLLWHEEL
#   define MINESWP_LEFT       BUTTON_LEFT
#   define MINESWP_RIGHT      BUTTON_RIGHT
#   define MINESWP_UP         BUTTON_MENU
#   define MINESWP_DOWN       BUTTON_PLAY
#   define MINESWP_NEXT       BUTTON_SCROLL_FWD
#   define MINESWP_PREV       BUTTON_SCROLL_BACK
#   define MINESWP_QUIT       (BUTTON_SELECT | BUTTON_MENU)
#   define MINESWP_TOGGLE_PRE BUTTON_SELECT
#   define MINESWP_TOGGLE     (BUTTON_SELECT | BUTTON_REL)
#   define MINESWP_DISCOVER   (BUTTON_SELECT | BUTTON_REPEAT)
#   define MINESWP_INFO       (BUTTON_SELECT | BUTTON_PLAY)

#elif (CONFIG_KEYPAD == IAUDIO_X5M5_PAD)
#   define MINESWP_LEFT     BUTTON_LEFT
#   define MINESWP_RIGHT    BUTTON_RIGHT
#   define MINESWP_UP       BUTTON_UP
#   define MINESWP_DOWN     BUTTON_DOWN
#   define MINESWP_QUIT     BUTTON_POWER
#   define MINESWP_TOGGLE   BUTTON_PLAY
#   define MINESWP_DISCOVER BUTTON_SELECT
#   define MINESWP_INFO     BUTTON_REC

#elif (CONFIG_KEYPAD == GIGABEAT_PAD)
#   define MINESWP_LEFT     BUTTON_LEFT
#   define MINESWP_RIGHT    BUTTON_RIGHT
#   define MINESWP_UP       BUTTON_UP
#   define MINESWP_DOWN     BUTTON_DOWN
#   define MINESWP_QUIT     BUTTON_POWER
#   define MINESWP_TOGGLE   BUTTON_A
#   define MINESWP_DISCOVER BUTTON_SELECT
#   define MINESWP_INFO     BUTTON_MENU

#elif (CONFIG_KEYPAD == SANSA_E200_PAD)

#   define MINESWP_SCROLLWHEEL
#   define MINESWP_LEFT     BUTTON_LEFT
#   define MINESWP_RIGHT    BUTTON_RIGHT
#   define MINESWP_UP       BUTTON_UP
#   define MINESWP_DOWN     BUTTON_DOWN
#   define MINESWP_QUIT     BUTTON_POWER
#   define MINESWP_NEXT     BUTTON_SCROLL_FWD
#   define MINESWP_PREV     BUTTON_SCROLL_BACK
#   define MINESWP_TOGGLE   BUTTON_REC
#   define MINESWP_DISCOVER BUTTON_SELECT
#   define MINESWP_INFO     (BUTTON_REC|BUTTON_REPEAT)

#elif (CONFIG_KEYPAD == SANSA_FUZE_PAD)

#   define MINESWP_LEFT     BUTTON_LEFT
#   define MINESWP_RIGHT    BUTTON_RIGHT
#   define MINESWP_UP       BUTTON_UP
#   define MINESWP_DOWN     BUTTON_DOWN
#   define MINESWP_QUIT     (BUTTON_HOME|BUTTON_REPEAT)
#   define MINESWP_TOGGLE   BUTTON_SCROLL_FWD
#   define MINESWP_DISCOVER BUTTON_SELECT
#   define MINESWP_INFO     BUTTON_SCROLL_BACK

#elif (CONFIG_KEYPAD == SANSA_C200_PAD) || \
(CONFIG_KEYPAD == SANSA_CLIP_PAD) || \
(CONFIG_KEYPAD == SANSA_M200_PAD)
#   define MINESWP_LEFT       BUTTON_LEFT
#   define MINESWP_RIGHT      BUTTON_RIGHT
#   define MINESWP_UP         BUTTON_UP
#   define MINESWP_DOWN       BUTTON_DOWN
#   define MINESWP_QUIT       BUTTON_POWER
#   define MINESWP_TOGGLE_PRE BUTTON_SELECT
#   define MINESWP_TOGGLE     (BUTTON_SELECT | BUTTON_REL)
#   define MINESWP_TOGGLE2    BUTTON_VOL_DOWN
#   define MINESWP_DISCOVER   (BUTTON_SELECT | BUTTON_REPEAT)
#   define MINESWP_DISCOVER2  BUTTON_VOL_UP
#   define MINESWP_INFO       (BUTTON_SELECT | BUTTON_UP)

#elif (CONFIG_KEYPAD == IRIVER_H10_PAD)
#   define MINESWP_LEFT     BUTTON_LEFT
#   define MINESWP_RIGHT    BUTTON_RIGHT
#   define MINESWP_UP       BUTTON_SCROLL_UP
#   define MINESWP_DOWN     BUTTON_SCROLL_DOWN
#   define MINESWP_QUIT     BUTTON_POWER
#   define MINESWP_TOGGLE   BUTTON_PLAY
#   define MINESWP_DISCOVER BUTTON_REW
#   define MINESWP_INFO     (BUTTON_REW | BUTTON_PLAY)

#elif (CONFIG_KEYPAD == GIGABEAT_S_PAD)
#   define MINESWP_LEFT     BUTTON_LEFT
#   define MINESWP_RIGHT    BUTTON_RIGHT
#   define MINESWP_UP       BUTTON_UP
#   define MINESWP_DOWN     BUTTON_DOWN
#   define MINESWP_QUIT     BUTTON_BACK
#   define MINESWP_TOGGLE   BUTTON_PLAY
#   define MINESWP_DISCOVER BUTTON_SELECT
#   define MINESWP_INFO     BUTTON_MENU

#elif (CONFIG_KEYPAD == MROBE100_PAD)
#   define MINESWP_LEFT     BUTTON_LEFT
#   define MINESWP_RIGHT    BUTTON_RIGHT
#   define MINESWP_UP       BUTTON_UP
#   define MINESWP_DOWN     BUTTON_DOWN
#   define MINESWP_QUIT     BUTTON_POWER
#   define MINESWP_TOGGLE   BUTTON_DISPLAY
#   define MINESWP_DISCOVER BUTTON_SELECT
#   define MINESWP_INFO     BUTTON_MENU

#elif CONFIG_KEYPAD == IAUDIO_M3_PAD
#   define MINESWP_LEFT     BUTTON_RC_REW
#   define MINESWP_RIGHT    BUTTON_RC_FF
#   define MINESWP_UP       BUTTON_RC_VOL_UP
#   define MINESWP_DOWN     BUTTON_RC_VOL_DOWN
#   define MINESWP_QUIT     BUTTON_RC_REC
#   define MINESWP_TOGGLE   BUTTON_RC_MODE
#   define MINESWP_DISCOVER BUTTON_RC_PLAY
#   define MINESWP_INFO     BUTTON_RC_MENU

#elif (CONFIG_KEYPAD == COWON_D2_PAD)
#   define MINESWP_QUIT     BUTTON_POWER

#elif CONFIG_KEYPAD == PHILIPS_HDD1630_PAD
#   define MINESWP_LEFT     BUTTON_LEFT
#   define MINESWP_RIGHT    BUTTON_RIGHT
#   define MINESWP_UP       BUTTON_UP
#   define MINESWP_DOWN     BUTTON_DOWN
#   define MINESWP_QUIT     BUTTON_POWER
#   define MINESWP_TOGGLE   BUTTON_VIEW
#   define MINESWP_DISCOVER BUTTON_SELECT
#   define MINESWP_INFO     BUTTON_MENU

#elif CONFIG_KEYPAD == PHILIPS_HDD6330_PAD
#   define MINESWP_LEFT     BUTTON_LEFT
#   define MINESWP_RIGHT    BUTTON_RIGHT
#   define MINESWP_UP       BUTTON_UP
#   define MINESWP_DOWN     BUTTON_DOWN
#   define MINESWP_QUIT     BUTTON_POWER
#   define MINESWP_TOGGLE   BUTTON_NEXT
#   define MINESWP_DISCOVER BUTTON_PLAY
#   define MINESWP_INFO     BUTTON_MENU

#elif CONFIG_KEYPAD == PHILIPS_SA9200_PAD
#   define MINESWP_LEFT     BUTTON_PREV
#   define MINESWP_RIGHT    BUTTON_NEXT
#   define MINESWP_UP       BUTTON_UP
#   define MINESWP_DOWN     BUTTON_DOWN
#   define MINESWP_QUIT     BUTTON_POWER
#   define MINESWP_TOGGLE   BUTTON_RIGHT
#   define MINESWP_DISCOVER BUTTON_PLAY
#   define MINESWP_INFO     BUTTON_MENU

#elif CONFIG_KEYPAD == ONDAVX747_PAD || \
CONFIG_KEYPAD == ONDAVX777_PAD || \
CONFIG_KEYPAD == MROBE500_PAD
#   define MINESWP_QUIT     BUTTON_POWER

#elif CONFIG_KEYPAD == TS28_PAD
#   define MINESWP_QUIT     BUTTON_BACK

#elif (CONFIG_KEYPAD == SAMSUNG_YH820_PAD)
#   define MINESWP_LEFT     BUTTON_LEFT
#   define MINESWP_RIGHT    BUTTON_RIGHT
#   define MINESWP_UP       BUTTON_UP
#   define MINESWP_DOWN     BUTTON_DOWN
#   define MINESWP_QUIT     (BUTTON_REW|BUTTON_REPEAT)
#   define MINESWP_TOGGLE   BUTTON_PLAY
#   define MINESWP_DISCOVER BUTTON_FFWD
#   define MINESWP_INFO     BUTTON_REC

#elif (CONFIG_KEYPAD == SAMSUNG_YH92X_PAD)
#   define MINESWP_LEFT     BUTTON_LEFT
#   define MINESWP_RIGHT    BUTTON_RIGHT
#   define MINESWP_UP       BUTTON_UP
#   define MINESWP_DOWN     BUTTON_DOWN
#   define MINESWP_QUIT     (BUTTON_REW|BUTTON_REPEAT)
#   define MINESWP_TOGGLE   (BUTTON_PLAY|BUTTON_REL)
#   define MINESWP_TOGGLE_PRE BUTTON_PLAY
#   define MINESWP_DISCOVER BUTTON_FFWD
#   define MINESWP_INFO     (BUTTON_PLAY|BUTTON_REPEAT)
#   define MINESWP_INFO_PRE BUTTON_PLAY

#elif (CONFIG_KEYPAD == PBELL_VIBE500_PAD)
#   define MINESWP_LEFT     BUTTON_PREV
#   define MINESWP_RIGHT    BUTTON_NEXT
#   define MINESWP_UP       BUTTON_UP
#   define MINESWP_DOWN     BUTTON_DOWN
#   define MINESWP_QUIT     BUTTON_REC
#   define MINESWP_TOGGLE   BUTTON_PLAY
#   define MINESWP_DISCOVER BUTTON_OK
#   define MINESWP_INFO     BUTTON_MENU

#elif CONFIG_KEYPAD == MPIO_HD200_PAD
#   define MINESWP_LEFT     BUTTON_VOL_DOWN
#   define MINESWP_RIGHT    BUTTON_VOL_UP
#   define MINESWP_UP       BUTTON_REW
#   define MINESWP_DOWN     BUTTON_FF
#   define MINESWP_QUIT     (BUTTON_REC|BUTTON_PLAY)
#   define MINESWP_TOGGLE   BUTTON_PLAY
#   define MINESWP_DISCOVER BUTTON_FUNC
#   define MINESWP_INFO     BUTTON_REC

#elif CONFIG_KEYPAD == MPIO_HD300_PAD
#   define MINESWP_LEFT     BUTTON_REW
#   define MINESWP_RIGHT    BUTTON_FF
#   define MINESWP_UP       BUTTON_UP
#   define MINESWP_DOWN     BUTTON_DOWN
#   define MINESWP_QUIT     (BUTTON_MENU|BUTTON_REPEAT)
#   define MINESWP_TOGGLE   BUTTON_ENTER
#   define MINESWP_DISCOVER BUTTON_PLAY
#   define MINESWP_INFO     (BUTTON_MENU|BUTTON_REL)

#elif CONFIG_KEYPAD == SANSA_FUZEPLUS_PAD
#   define MINESWP_LEFT     BUTTON_LEFT
#   define MINESWP_RIGHT    BUTTON_RIGHT
#   define MINESWP_UP       BUTTON_UP
#   define MINESWP_DOWN     BUTTON_DOWN
#   define MINESWP_QUIT     BUTTON_POWER
#   define MINESWP_TOGGLE   BUTTON_SELECT
#   define MINESWP_DISCOVER BUTTON_PLAYPAUSE
#   define MINESWP_NEXT     BUTTON_BOTTOMRIGHT
#   define MINESWP_PREV     BUTTON_BOTTOMLEFT
#   define MINESWP_INFO     BUTTON_BACK


#elif (CONFIG_KEYPAD == SANSA_CONNECT_PAD)
#   define MINESWP_SCROLLWHEEL
#   define MINESWP_LEFT     BUTTON_LEFT
#   define MINESWP_RIGHT    BUTTON_RIGHT
#   define MINESWP_UP       BUTTON_UP
#   define MINESWP_DOWN     BUTTON_DOWN
#   define MINESWP_QUIT     BUTTON_POWER
#   define MINESWP_NEXT     BUTTON_SCROLL_FWD
#   define MINESWP_PREV     BUTTON_SCROLL_BACK
#   define MINESWP_TOGGLE   BUTTON_NEXT
#   define MINESWP_DISCOVER BUTTON_SELECT
#   define MINESWP_INFO     BUTTON_PREV

#elif (CONFIG_KEYPAD == SAMSUNG_YPR0_PAD)
#   define MINESWP_LEFT     BUTTON_LEFT
#   define MINESWP_RIGHT    BUTTON_RIGHT
#   define MINESWP_UP       BUTTON_UP
#   define MINESWP_DOWN     BUTTON_DOWN
#   define MINESWP_QUIT     BUTTON_BACK
#   define MINESWP_TOGGLE   BUTTON_USER
#   define MINESWP_DISCOVER BUTTON_SELECT
#   define MINESWP_INFO     BUTTON_MENU

#elif (CONFIG_KEYPAD == HM60X_PAD)

#   define MINESWP_LEFT     BUTTON_LEFT
#   define MINESWP_RIGHT    BUTTON_RIGHT
#   define MINESWP_UP       BUTTON_UP
#   define MINESWP_DOWN     BUTTON_DOWN
#   define MINESWP_QUIT     BUTTON_POWER
#   define MINESWP_TOGGLE   (BUTTON_LEFT|BUTTON_POWER)
#   define MINESWP_DISCOVER BUTTON_SELECT
#   define MINESWP_INFO     (BUTTON_UP|BUTTON_POWER)

#elif (CONFIG_KEYPAD == HM801_PAD)

#   define MINESWP_LEFT     BUTTON_LEFT
#   define MINESWP_RIGHT    BUTTON_RIGHT
#   define MINESWP_UP       BUTTON_UP
#   define MINESWP_DOWN     BUTTON_DOWN
#   define MINESWP_QUIT     BUTTON_POWER
#   define MINESWP_TOGGLE   BUTTON_PLAY
#   define MINESWP_DISCOVER BUTTON_SELECT
#   define MINESWP_INFO     BUTTON_PREV

#elif (CONFIG_KEYPAD == CREATIVE_ZENXFI3_PAD)

#   define MINESWP_LEFT     BUTTON_BACK
#   define MINESWP_RIGHT    BUTTON_MENU
#   define MINESWP_UP       BUTTON_UP
#   define MINESWP_DOWN     BUTTON_DOWN
#   define MINESWP_QUIT     BUTTON_POWER
#   define MINESWP_TOGGLE   BUTTON_VOL_UP
#   define MINESWP_DISCOVER BUTTON_PLAY
#   define MINESWP_INFO     BUTTON_VOL_DOWN

#elif CONFIG_KEYPAD == SONY_NWZ_PAD
#define MINESWP_LEFT        BUTTON_LEFT
#define MINESWP_RIGHT       BUTTON_RIGHT
#define MINESWP_UP          BUTTON_UP
#define MINESWP_DOWN        BUTTON_DOWN
#define MINESWP_QUIT        BUTTON_BACK
#define MINESWP_TOGGLE      BUTTON_PLAY
#define MINESWP_DISCOVER    (BUTTON_PLAY|BUTTON_REPEAT)
#define MINESWP_INFO        BUTTON_POWER

#elif CONFIG_KEYPAD == CREATIVE_ZEN_PAD
#define MINESWP_LEFT        BUTTON_LEFT
#define MINESWP_RIGHT       BUTTON_RIGHT
#define MINESWP_UP          BUTTON_UP
#define MINESWP_DOWN        BUTTON_DOWN
#define MINESWP_QUIT        BUTTON_BACK
#define MINESWP_TOGGLE      BUTTON_PLAYPAUSE
#define MINESWP_DISCOVER    BUTTON_SELECT
#define MINESWP_INFO        BUTTON_MENU

#elif CONFIG_KEYPAD == AGPTEK_ROCKER_PAD
#define MINESWP_LEFT        BUTTON_LEFT
#define MINESWP_RIGHT       BUTTON_RIGHT
#define MINESWP_UP          BUTTON_UP
#define MINESWP_DOWN        BUTTON_DOWN
#define MINESWP_QUIT        BUTTON_POWER
#define MINESWP_TOGGLE      BUTTON_VOLUP
#define MINESWP_DISCOVER    BUTTON_SELECT
#define MINESWP_INFO        BUTTON_VOLDOWN

#elif (CONFIG_KEYPAD == DX50_PAD)
#   define MINESWP_QUIT     (BUTTON_POWER|BUTTON_REL)

#elif CONFIG_KEYPAD == CREATIVE_ZENXFI2_PAD
#   define MINESWP_QUIT     BUTTON_POWER

#elif (CONFIG_KEYPAD == XDUOO_X3_PAD)
#   define MINESWP_LEFT       BUTTON_PREV
#   define MINESWP_RIGHT      BUTTON_NEXT
#   define MINESWP_UP         BUTTON_HOME
#   define MINESWP_DOWN       BUTTON_OPTION
#   define MINESWP_QUIT       BUTTON_POWER
#   define MINESWP_TOGGLE_PRE BUTTON_PLAY
#   define MINESWP_TOGGLE     (BUTTON_PLAY | BUTTON_REL)
#   define MINESWP_TOGGLE2    BUTTON_VOL_DOWN
#   define MINESWP_DISCOVER   (BUTTON_PLAY | BUTTON_REPEAT)
#   define MINESWP_DISCOVER2  BUTTON_VOL_UP
#   define MINESWP_INFO       (BUTTON_PLAY | BUTTON_OPTION)

#elif (CONFIG_KEYPAD == XDUOO_X3II_PAD) || (CONFIG_KEYPAD == XDUOO_X20_PAD)
#   define MINESWP_LEFT       BUTTON_PREV
#   define MINESWP_RIGHT      BUTTON_NEXT
#   define MINESWP_UP         BUTTON_HOME
#   define MINESWP_DOWN       BUTTON_OPTION
#   define MINESWP_QUIT       BUTTON_POWER
#   define MINESWP_TOGGLE_PRE BUTTON_PLAY
#   define MINESWP_TOGGLE     (BUTTON_PLAY | BUTTON_REL)
#   define MINESWP_TOGGLE2    BUTTON_VOL_DOWN
#   define MINESWP_DISCOVER   (BUTTON_PLAY | BUTTON_REPEAT)
#   define MINESWP_DISCOVER2  BUTTON_VOL_UP
#   define MINESWP_INFO       (BUTTON_PLAY | BUTTON_OPTION)

#elif (CONFIG_KEYPAD == IHIFI_770_PAD) || (CONFIG_KEYPAD == IHIFI_800_PAD)
#   define MINESWP_LEFT       BUTTON_HOME
#   define MINESWP_RIGHT      BUTTON_VOL_DOWN
#   define MINESWP_UP         BUTTON_PREV
#   define MINESWP_DOWN       BUTTON_NEXT
#   define MINESWP_QUIT       BUTTON_POWER
#   define MINESWP_TOGGLE_PRE BUTTON_PLAY
#   define MINESWP_TOGGLE     (BUTTON_POWER | BUTTON_PREV)
#   define MINESWP_TOGGLE2    (BUTTON_POWER | BUTTON_NEXT)
#   define MINESWP_DISCOVER   (BUTTON_POWER | BUTTON_VOL_UP)
#   define MINESWP_DISCOVER2  (BUTTON_POWER | BUTTON_VOL_DOWN)
#   define MINESWP_INFO       (BUTTON_POWER | BUTTON_HOME)

#elif (CONFIG_KEYPAD == EROSQ_PAD)
#   define MINESWP_LEFT       BUTTON_SCROLL_BACK
#   define MINESWP_RIGHT      BUTTON_SCROLL_FWD
#   define MINESWP_UP         BUTTON_PREV
#   define MINESWP_DOWN       BUTTON_NEXT
#   define MINESWP_QUIT       BUTTON_POWER
#   define MINESWP_TOGGLE_PRE BUTTON_PLAY
#   define MINESWP_TOGGLE     (BUTTON_PLAY | BUTTON_REL)
#   define MINESWP_DISCOVER   (BUTTON_PLAY | BUTTON_REPEAT)
#   define MINESWP_INFO       BUTTON_VOL_UP

#elif CONFIG_KEYPAD == FIIO_M3K_PAD
#   define MINESWP_LEFT         BUTTON_LEFT
#   define MINESWP_RIGHT        BUTTON_RIGHT
#   define MINESWP_UP           BUTTON_UP
#   define MINESWP_DOWN         BUTTON_DOWN
#   define MINESWP_QUIT         BUTTON_POWER
#   define MINESWP_TOGGLE_PRE   BUTTON_SELECT
#   define MINESWP_TOGGLE       (BUTTON_SELECT|BUTTON_REL)
#   define MINESWP_DISCOVER     (BUTTON_SELECT|BUTTON_REPEAT)
#   define MINESWP_INFO         BUTTON_MENU

#elif CONFIG_KEYPAD == MA_PAD
#   define MINESWP_LEFT         BUTTON_LEFT
#   define MINESWP_RIGHT        BUTTON_RIGHT
#   define MINESWP_UP           BUTTON_UP
#   define MINESWP_DOWN         BUTTON_DOWN
#   define MINESWP_QUIT         BUTTON_BACK
#   define MINESWP_TOGGLE_PRE   BUTTON_PLAY
#   define MINESWP_TOGGLE       (BUTTON_PLAY|BUTTON_REL)
#   define MINESWP_DISCOVER     (BUTTON_MENU|BUTTON_REPEAT)
#   define MINESWP_INFO         BUTTON_MENU

#elif CONFIG_KEYPAD == SHANLING_Q1_PAD || CONFIG_KEYPAD == HIBY_R3PROII_PAD || CONFIG_KEYPAD == HIDIZS_AP80MAX_PAD
/* use touchscreen */

#elif CONFIG_KEYPAD == RG_NANO_PAD
#   define MINESWP_LEFT         BUTTON_LEFT
#   define MINESWP_RIGHT        BUTTON_RIGHT
#   define MINESWP_UP           BUTTON_UP
#   define MINESWP_DOWN         BUTTON_DOWN
#   define MINESWP_QUIT         BUTTON_START
#   define MINESWP_TOGGLE       BUTTON_X
#   define MINESWP_DISCOVER     BUTTON_A
#   define MINESWP_INFO         BUTTON_Y

#elif CONFIG_KEYPAD == N3DS_PAD
#   define MINESWP_LEFT         BUTTON_LEFT
#   define MINESWP_RIGHT        BUTTON_RIGHT
#   define MINESWP_UP           BUTTON_UP
#   define MINESWP_DOWN         BUTTON_DOWN
#   define MINESWP_QUIT         BUTTON_BACK
#   define MINESWP_TOGGLE       BUTTON_USER
#   define MINESWP_DISCOVER     BUTTON_SELECT
#   define MINESWP_INFO         BUTTON_MENU

#elif CONFIG_KEYPAD == ECHO_R1_PAD
#   define MINESWP_LEFT         BUTTON_LEFT
#   define MINESWP_RIGHT        BUTTON_RIGHT
#   define MINESWP_UP           BUTTON_UP
#   define MINESWP_DOWN         BUTTON_DOWN
#   define MINESWP_QUIT         BUTTON_POWER
#   define MINESWP_TOGGLE       BUTTON_B
#   define MINESWP_DISCOVER     BUTTON_A
#   define MINESWP_INFO         BUTTON_START

#elif defined(HAVE_GAME_KEYS)
/* A game for a pointer, not A and B: the centre digs, Menu flags and Back
 * leaves, as in the apps */
PLUGIN_OWN_KEYS
#   define MINESWP_LEFT       BUTTON_LEFT
#   define MINESWP_RIGHT      BUTTON_RIGHT
#   define MINESWP_UP         BUTTON_UP
#   define MINESWP_DOWN       BUTTON_DOWN
#   define MINESWP_QUIT       BUTTON_BACK
#   define MINESWP_TOGGLE     BUTTON_MENU
#   define MINESWP_DISCOVER_PRE BUTTON_SELECT
#   define MINESWP_DISCOVER   (BUTTON_SELECT | BUTTON_REL)
#   define MINESWP_INFO       (BUTTON_SELECT | BUTTON_REPEAT)

#elif CONFIG_KEYPAD == YP3_PAD
#   define MINESWP_LEFT       BUTTON_LEFT
#   define MINESWP_RIGHT      BUTTON_RIGHT
#   define MINESWP_UP         BUTTON_UP
#   define MINESWP_DOWN       BUTTON_DOWN
#   define MINESWP_QUIT       (BUTTON_SELECT | BUTTON_REPEAT)
#ifdef TS17_LARK
/* The TS17's ring and centre share one ladder, so no ring chord can be
 * pressed there: vol+ (which can be held with a ring key) takes SELECT's
 * place in chords and a tap of on/off is pause/menu. */
#   define MINESWP_TOGGLE     (BUTTON_VOL_UP | BUTTON_LEFT)
#else
#   define MINESWP_TOGGLE     (BUTTON_SELECT | BUTTON_LEFT)
#endif
#   define MINESWP_DISCOVER   (BUTTON_SELECT | BUTTON_REL)
#ifdef TS17_LARK
#   define MINESWP_INFO       (BUTTON_VOL_UP | BUTTON_RIGHT)
#else
#   define MINESWP_INFO       (BUTTON_SELECT | BUTTON_RIGHT)
#endif

#elif CONFIG_KEYPAD == PSP_PAD
#   define MINESWP_LEFT         BUTTON_LEFT
#   define MINESWP_RIGHT        BUTTON_RIGHT
#   define MINESWP_UP           BUTTON_UP
#   define MINESWP_DOWN         BUTTON_DOWN
#   define MINESWP_QUIT         BUTTON_BACK
#   define MINESWP_TOGGLE       BUTTON_USER
#   define MINESWP_DISCOVER     BUTTON_SELECT
#   define MINESWP_INFO         BUTTON_MENU

#else
#error No keymap defined!
#endif

#ifdef HAVE_TOUCHSCREEN
#ifndef MINESWP_QUIT
#   define MINESWP_QUIT     BUTTON_TOPLEFT
#endif
#ifndef MINESWP_LEFT
#   define MINESWP_LEFT     BUTTON_MIDLEFT
#endif
#ifndef MINESWP_RIGHT
#   define MINESWP_RIGHT    BUTTON_MIDRIGHT
#endif
#ifndef MINESWP_UP
#   define MINESWP_UP       BUTTON_TOPMIDDLE
#endif
#ifndef MINESWP_DOWN
#   define MINESWP_DOWN     BUTTON_BOTTOMMIDDLE
#endif
#ifndef MINESWP_TOGGLE
#   define MINESWP_TOGGLE   BUTTON_CENTER
#endif
#ifndef MINESWP_DISCOVER
#   define MINESWP_DISCOVER BUTTON_BOTTOMLEFT
#endif
#ifndef MINESWP_INFO
#   define MINESWP_INFO     BUTTON_BOTTOMRIGHT
#endif
#endif

extern const fb_data minesweeper_tiles[];

#ifdef HAVE_LCD_COLOR
#   if ( LCD_HEIGHT * LCD_WIDTH ) / ( 16 * 16 ) >= 130
        /* We want to have at least 130 tiles on the screen */
#       define TileSize 16
#   elif ( LCD_HEIGHT * LCD_WIDTH ) / ( 12 * 12 ) >= 130
#       define TileSize 12
#   else
#       define TileSize 10
#   endif
#   define BackgroundColor LCD_RGBPACK( 128, 128, 128 )
#elif LCD_DEPTH > 1
#   define TileSize 12
#else
#   define TileSize 8
#endif

#define Mine         9
#define Flag         10
#define Unknown      11
#define ExplodedMine 12
#define WrongFlag    13
#define CorrectFlag  14

#define draw_tile( num, x, y ) \
    rb->lcd_bitmap_part( minesweeper_tiles, 0, num * TileSize, \
                         TileSize, left+x*TileSize, top+y*TileSize, \
                         TileSize, TileSize )

#define invert_tile( x, y ) \
    rb->lcd_set_drawmode(DRMODE_COMPLEMENT); \
    rb->lcd_fillrect( left+x*TileSize, top+y*TileSize, TileSize, TileSize ); \
    rb->lcd_set_drawmode(DRMODE_SOLID);
#endif /* !NATIVE_TOUCH */


/* the tile struct
 * if there is a mine, mine is true
 * if tile is known by player, known is true
 * if tile has a flag, flag is true
 * neighbors is the total number of mines arround tile
 */
typedef struct tile
{
    unsigned char mine : 1;
    unsigned char known : 1;
    unsigned char flag : 1;
    unsigned char neighbors : 4;
} tile;

/* the height and width of the field */
#ifdef NATIVE_TOUCH     /* it scrolls */
#define MAX_HEIGHT 16
#define MAX_WIDTH  16
#else
#define MAX_HEIGHT (LCD_HEIGHT/TileSize)
#define MAX_WIDTH  (LCD_WIDTH/TileSize)
#endif
static int height = MAX_HEIGHT;
static int width = MAX_WIDTH;
#ifndef NATIVE_TOUCH
static int top;
static int left;
#endif

/* The Minefield. Caution it is defined as Y, X! Not the opposite. */
static tile minefield[MAX_HEIGHT][MAX_WIDTH];

/* total number of mines on the game */
static int mine_num = 0;

/* percentage of mines on minefield used during generation */
static int percent = 16;

/* number of tiles left on the game */
static int tiles_left;

/* Because mines are set after the first move... */
static bool no_mines = true;

/* We need a stack (created on discover()) for the cascade algorithm. */
static int stack_pos = 0;

/* It holds a row and a column for each tile that waits there. */
#ifdef HAVE_PLUGIN_REPAIRS
#define STACK_SIZE (2*height*width)
#else
#define STACK_SIZE (height*width)
#endif

#if defined(HAVE_TOUCHSCREEN) && !defined(NATIVE_TOUCH)

#include "lib/pluginlib_touchscreen.h"
static struct ts_raster mine_raster = { 0, 0, MAX_WIDTH, MAX_HEIGHT, TileSize, TileSize };
#endif


static void push( int *stack, int y, int x )
{
#ifdef HAVE_PLUGIN_REPAIRS
    if( stack_pos < STACK_SIZE )
#else
    if( stack_pos <= STACK_SIZE )
#endif
    {
        stack[++stack_pos] = y;
        stack[++stack_pos] = x;
    }
}

/* Unveil tiles and push them to stack if they are empty. */
static void unveil( int *stack, int y, int x )
{
    if( x < 0 || y < 0 || x > width - 1 || y > height - 1
       || minefield[y][x].known
       || minefield[y][x].mine || minefield[y][x].flag ) return;

    minefield[y][x].known = 1;

    if( minefield[y][x].neighbors == 0 )
        push( stack, y, x );
}

static int is_flagged( int y, int x )
{
    if( x >= 0 && y >= 0 && x < width && y < height && minefield[y][x].flag )
        return 1;
    return 0;
}

static int neighbors_flagged( int y, int x )
{
    return is_flagged( y-1, x-1 ) +
           is_flagged( y-1, x ) +
           is_flagged( y-1, x+1 ) +
           is_flagged( y, x-1 ) +
           is_flagged( y, x ) +
           is_flagged( y, x+1 ) +
           is_flagged( y+1, x-1 ) +
           is_flagged( y+1, x ) +
           is_flagged( y+1, x+1 );
}

static bool discover( int y, int x, bool explore_neighbors )
{
    /* Selected tile. */
    if( x < 0 || y < 0 || x > width - 1 || y > height - 1)
        return false;

    if( minefield[y][x].known || minefield[y][x].mine || minefield[y][x].flag )
    {
        if( !minefield[y][x].flag && minefield[y][x].mine )
            return true;

        if( explore_neighbors && minefield[y][x].known &&
            minefield[y][x].neighbors == neighbors_flagged( y, x ) )
        {
            return discover( y-1, x-1, false ) ||
                   discover( y-1, x, false ) ||
                   discover( y-1, x+1, false ) ||
                   discover( y, x-1, false ) ||
                   discover( y, x, false ) ||
                   discover( y, x+1, false ) ||
                   discover( y+1, x-1, false ) ||
                   discover( y+1, x, false ) ||
                   discover( y+1, x+1, false );
        }

        return false;
    }

    minefield[y][x].known = 1;
    /* Exit if the tile is not empty. (no mines nearby) */
    if( minefield[y][x].neighbors ) return false;

#ifdef HAVE_PLUGIN_REPAIRS
    int stack[STACK_SIZE+1];    /* the first one is not used */
#else
    int stack[STACK_SIZE];
#endif

    push( stack, y, x );

    /* Scan all nearby tiles. If we meet a tile with a number we just unveil
     * it. If we meet an empty tile, we push the location in stack. For each
     * location in stack we do the same thing. (scan again all nearby tiles)
     */
    while( stack_pos )
    {
        /* Pop x, y from stack. */
        x = stack[stack_pos--];
        y = stack[stack_pos--];

        unveil( stack, y-1, x-1 );
        unveil( stack, y-1, x   );
        unveil( stack, y-1, x+1 );
        unveil( stack, y,   x+1 );
        unveil( stack, y+1, x+1 );
        unveil( stack, y+1, x   );
        unveil( stack, y+1, x-1 );
        unveil( stack, y,   x-1 );
    }

    return false;
}

/* Reset the whole board for a new game. */
static void minesweeper_init( void )
{
    rb->memset(minefield, 0, sizeof(minefield));
    no_mines = true;
    tiles_left = width*height;
}


/* put mines on the mine field */
/* there is p% chance that a tile is a mine */
/* if the tile has coordinates (x,y), or is adjacent to those,
 * then it can't be a mine because that would reduce the game
 * from a logic game to a guessing game. */
static void minesweeper_putmines( int p, int x, int y )
{
    int i,j;

    mine_num = 0;
    for( i = 0; i < height; i++ )
    {
        for( j = 0; j < width; j++ )
        {
            if( rb->rand()%100 < p
                && !( i>=y-1 && i<=y+1 && j>=x-1 && j<=x+1 ) )
            {
                minefield[i][j].mine = 1;
                mine_num++;
            }
            else
            {
                minefield[i][j].mine = 0;
            }
            minefield[i][j].neighbors = 0;
        }
    }

    /* we need to compute the neighbor element for each tile */
    for( i = 0; i < height; i++ )
    {
        for( j = 0; j < width; j++ )
        {
            if( i > 0 )
            {
                if( j > 0 )
                    minefield[i][j].neighbors += minefield[i-1][j-1].mine;
                minefield[i][j].neighbors += minefield[i-1][j].mine;
                if( j < width - 1 )
                    minefield[i][j].neighbors += minefield[i-1][j+1].mine;
            }
            if( j > 0 )
                minefield[i][j].neighbors += minefield[i][j-1].mine;
            if( j < width - 1 )
                minefield[i][j].neighbors += minefield[i][j+1].mine;
            if( i < height - 1 )
            {
                if( j > 0 )
                    minefield[i][j].neighbors += minefield[i+1][j-1].mine;
                minefield[i][j].neighbors += minefield[i+1][j].mine;
                if( j < width - 1 )
                    minefield[i][j].neighbors += minefield[i+1][j+1].mine;
            }
        }
    }

    no_mines = false;

    /* In case the user is lucky and there are no mines positioned. */
    if( !mine_num && height*width != 1 )
    {
        minesweeper_putmines(p, x, y);
    }
}

#ifndef NATIVE_TOUCH
/* A function that will uncover all the board, when the user wins or loses.
   can easily be expanded, (just a call assigned to a button) as a solver. */
static void mine_show( void )
{
    int i, j, button;

    for( i = 0; i < height; i++ )
    {
        for( j = 0; j < width; j++ )
        {
            if( minefield[i][j].mine )
            {
                if( minefield[i][j].known )
                    draw_tile( ExplodedMine, j, i );
                else if( minefield[i][j].flag )
                    draw_tile( CorrectFlag, j, i );
                else
                    draw_tile( Mine, j, i );
            }
            else
            {
                if( minefield[i][j].flag )
                    draw_tile( WrongFlag, j, i );
                else
                    draw_tile( minefield[i][j].neighbors, j, i );
            }
        }
    }
    rb->lcd_update();

    do
        button = rb->button_get(true);
    while( ( button == BUTTON_NONE )
           || ( button & (BUTTON_REL|BUTTON_REPEAT) ) );
#ifdef HAVE_TOUCHSCREEN
    button = BUTTON_NONE;
#endif
}

#endif /* !NATIVE_TOUCH */

static int count_tiles_left( void )
{
    int tiles = 0;
    int i, j;
    for( i = 0; i < height; i++ )
        for( j = 0; j < width; j++ )
             if( minefield[i][j].known == 0 )
                tiles++;
    return tiles;
}

static int count_flags( void )
{
    int flags = 0;
    int i, j;
    for( i = 0; i < height; i++ )
        for( j = 0; j < width; j++ )
             if( minefield[i][j].flag == 1 )
                flags++;
    return flags;
}

#ifndef NATIVE_TOUCH
/* welcome screen where player can chose mine percentage */
static enum minesweeper_status menu( void )
{
    int selection = 0, result = MINESWEEPER_QUIT;
    bool menu_quit = false;

    MENUITEM_STRINGLIST( menu, "Minesweeper", NULL, "Play Minesweeper",
                         "Mine Percentage", "Number of Rows",
                         "Number of Columns", "Playback Control", "Quit" );

#ifdef HAVE_LCD_COLOR
    rb->lcd_set_foreground( rb->global_settings->fg_color );
    rb->lcd_set_background( rb->global_settings->bg_color );
#endif

    while( !menu_quit )
    {
        switch( rb->do_menu( &menu, &selection, NULL, false ) )
        {
            case 0:
                result = MINESWEEPER_WIN; /* start playing */
                menu_quit = true;
                break;

            case 1:
                rb->set_int( "Mine Percentage", "%", UNIT_INT, &percent, NULL,
                             1, 2, 98, NULL );
                break;

            case 2:
                rb->set_int( "Number of Rows", "", UNIT_INT, &height, NULL,
                             1, 1, MAX_HEIGHT, NULL );
                break;

            case 3:
                rb->set_int( "Number of Columns", "", UNIT_INT, &width, NULL,
                             1, 1, MAX_WIDTH, NULL );
                break;

            case 4:
                playback_control( NULL );
                break;

            default:
                result = MINESWEEPER_QUIT; /* quit program */
                menu_quit = true;
                break;
        }
    }

    return result;
}

/* the big and ugly game function */
static enum minesweeper_status minesweeper( void )
{
    int i, j;
    int button;
#if defined(HAVE_TOUCHSCREEN) || defined(MINESWP_TOGGLE_PRE) || defined(MINESWP_INFO_PRE) || \
    defined(MINESWP_DISCOVER_PRE)
    int lastbutton = BUTTON_NONE;
#endif

    /* the cursor coordinates */
    int x=0, y=0;

    /**
     * Show the menu
     */
    if( ( i = menu() ) != MINESWEEPER_WIN ) return i;

    /**
     * Init game
     */
    top = (LCD_HEIGHT-height*TileSize)/2;
    left = (LCD_WIDTH-width*TileSize)/2;

#ifdef HAVE_TOUCHSCREEN
    mine_raster.tl_x = left;
    mine_raster.tl_y = top;
    mine_raster.width = width*TileSize;
    mine_raster.height = height*TileSize;
#endif


    minesweeper_init();
    x = 0;
    y = 0;

    /**
     * Play
     */
    while( true )
    {

        /* clear the screen buffer */
#ifdef HAVE_LCD_COLOR
        rb->lcd_set_background( BackgroundColor );
#endif
        rb->lcd_clear_display();

        /* display the mine field */
        for( i = 0; i < height; i++ )
        {
            for( j = 0; j < width; j++ )
            {
                if( minefield[i][j].known )
                {
                    draw_tile( minefield[i][j].neighbors, j, i );
                }
                else if(minefield[i][j].flag)
                {
                    draw_tile( Flag, j, i );
                }
                else
                {
                    draw_tile( Unknown, j, i );
                }
            }
        }

        /* display the cursor */
        invert_tile( x, y );

        /* update the screen */
        rb->lcd_update();

        button = rb->button_get(true);
#ifdef HAVE_TOUCHSCREEN
        if(button & BUTTON_TOUCHSCREEN)
        {
            struct ts_raster_result res;
            if(touchscreen_map_raster(&mine_raster, rb->button_get_data() >> 16, rb->button_get_data() & 0xffff, &res) == 1)
            {
                button &= ~BUTTON_TOUCHSCREEN;
                lastbutton &= ~BUTTON_TOUCHSCREEN;

                if(button & BUTTON_REPEAT && lastbutton != MINESWP_TOGGLE && lastbutton ^ BUTTON_REPEAT)
                    button = MINESWP_TOGGLE;
                else if(button == BUTTON_REL && lastbutton ^ BUTTON_REPEAT)
                    button = MINESWP_DISCOVER;
                else
                    button |= BUTTON_TOUCHSCREEN;

                x = res.x;
                y = res.y;
            }
        }
#endif
        switch(button)
        {
            /* quit minesweeper (you really shouldn't use this button ...) */
#ifdef MINESWP_RC_QUIT
            case MINESWP_RC_QUIT:
#endif
#ifdef HAVE_PAD_BUTTONS
            case BUTTON_PAD_MENU:
            case BUTTON_PAD_HOME:
#endif
            case MINESWP_QUIT:
                return MINESWEEPER_QUIT;

            /* move cursor left */
            case MINESWP_LEFT:
            case MINESWP_LEFT|BUTTON_REPEAT:
                if( --x < 0)
                    x += width;
                break;

            /* move cursor right */
            case MINESWP_RIGHT:
            case MINESWP_RIGHT|BUTTON_REPEAT:
                if( ++x >= width )
                    x -= width;
                break;

            /* move cursor down */
            case MINESWP_DOWN:
            case MINESWP_DOWN|BUTTON_REPEAT:
                if( ++y >= height )
                    y -= height;
                break;

            /* move cursor up */
            case MINESWP_UP:
            case MINESWP_UP|BUTTON_REPEAT:
                if( --y < 0 )
                    y += height;
                break;

            /*move cursor though the entire field*/
#ifdef MINESWP_SCROLLWHEEL
            case MINESWP_NEXT:
            case MINESWP_NEXT|BUTTON_REPEAT:
                if (x == width -1 ) {
                    if( ++y >= height )
                        y -= height;
                }
                if( ++x >= width )
                    x -= width;
                break;

            case MINESWP_PREV:
            case MINESWP_PREV|BUTTON_REPEAT:
                if (x == 0) {
                    if( --y < 0 )
                        y += height;
                }
                if( --x < 0 )
                    x += width;
                break;
#endif
            /* discover a tile (and it's neighbors if .neighbors == 0) */
            case MINESWP_DISCOVER:
#ifdef MINESWP_DISCOVER_PRE
                if( lastbutton != MINESWP_DISCOVER_PRE )
                    break;
#endif
#ifdef MINESWP_DISCOVER2
            case MINESWP_DISCOVER2:
#endif
#ifdef HAVE_PAD_BUTTONS
            case BUTTON_PAD_A:
#endif
                if( minefield[y][x].flag ) break;
                /* we put the mines on the first "click" so that you don't
                 * lose on the first "click" */
                if( tiles_left == width*height && no_mines )
                    minesweeper_putmines(percent,x,y);

                if( discover( y, x, true ) )
                {
                    minefield[y][x].known = 1;
                    return MINESWEEPER_LOSE;
                }

                tiles_left = count_tiles_left();
                if( tiles_left == mine_num )
                {
                    return MINESWEEPER_WIN;
                }
                break;

            /* toggle flag under cursor */
            case MINESWP_TOGGLE:
#ifdef MINESWP_TOGGLE_PRE
                if( lastbutton != MINESWP_TOGGLE_PRE )
                    break;
#endif
#ifdef MINESWP_TOGGLE2
            case MINESWP_TOGGLE2:
#endif
#ifdef HAVE_PAD_BUTTONS
            case BUTTON_PAD_B:
#endif
                if( !minefield[y][x].known )
                    minefield[y][x].flag = !minefield[y][x].flag;
                break;

            /* show how many mines you think you have found and how many
             * there really are on the game */
            case MINESWP_INFO:
#ifdef MINESWP_INFO_PRE
                if( lastbutton != MINESWP_INFO_PRE )
                    break;
#endif
#ifdef HAVE_PAD_BUTTONS
            case BUTTON_PAD_VIEW:
#endif
                if( no_mines )
                    break;
                int flags_used = count_flags();
                if (flags_used == 1) {
                    rb->splashf( HZ*2, "You marked 1 field. There are %d mines.",
                                mine_num );
                }
                else
                {
                    rb->splashf( HZ*2, "You marked %d fields. There are %d mines.",
                                flags_used, mine_num );
                }
                break;

            default:
                if( rb->default_event_handler( button ) == SYS_USB_CONNECTED )
                    return MINESWEEPER_USB;
                break;
        }
#if defined(HAVE_TOUCHSCREEN) || defined(MINESWP_TOGGLE_PRE) || defined(MINESWP_INFO_PRE) || \
    defined(MINESWP_DISCOVER_PRE)
        if( button != BUTTON_NONE )
            lastbutton = button;
#endif
    }

}

/* plugin entry point */
enum plugin_status plugin_start(const void* parameter)
{
    bool exit = false;

    (void)parameter;
#if LCD_DEPTH > 1
    rb->lcd_set_backdrop(NULL);
#endif

    while( !exit )
    {
        switch( minesweeper() )
        {
            case MINESWEEPER_WIN:
                rb->splash( HZ, "You Win!" );
                rb->lcd_clear_display();
                mine_show();
                break;

            case MINESWEEPER_LOSE:
                rb->splash( HZ, "You Lose!" );
                rb->lcd_clear_display();
                mine_show();
                break;

            case MINESWEEPER_USB:
                return PLUGIN_USB_CONNECTED;

            case MINESWEEPER_QUIT:
                exit = true;
                break;

            default:
                break;
        }
    }

    return PLUGIN_OK;
}

#else /* NATIVE_TOUCH */

/* By touch: a tap opens a tile, or puts a flag there if the switch below the
 * field says so, and a finger held on a tile always does. A field larger than
 * the screen is dragged. */

enum { ID_FIELD = 1, ID_OPEN, ID_FLAG, ID_NEW_GAME };

enum game_state { UNTOUCHED, PLAYING, WON, LOST };

static enum game_state state;
static int seconds;
static bool tap_flags;                  /* the switch */
static int cursor_x, cursor_y;          /* a game controller's */
static bool cursor_shown;

/* ---- the choices ---- */

static const ui_text_id size_names[] = {
    MINES_SMALL, MINES_MEDIUM, MINES_LARGE,
};
static const unsigned char sizes[] = { 8, 12, 16 };     /* columns */
static const ui_text_id amount_names[] = {
    MINES_FEW, MINES_NORMAL, MINES_MANY,
};
static const unsigned char amounts[] = { 12, 16, 20 };  /* percent */

static int choice_of( const unsigned char *values, int value )
{
    int choice = 0;

    while( choice < 2 && values[choice] < value )
        choice++;
    return choice;
}

/* ---- where things are ---- */

static struct rect view, switch_area;   /* the field is seen in the view */
static int tile_size;
static int scroll_x, scroll_y;          /* pixels */

/* A small field is as wide as the screen. Of a larger one the last column in
 * view is cut in half, to show that there is more. */
static void lay_out( void )
{
    struct rect area = ui_screen_area();

    rect_cut_top( &area, ui_metrics.header + ui_metrics.gap / 2 );
    switch_area = ui_cut_buttons( &area );
    rect_cut_bottom( &area, ui_metrics.gap );
    view = (struct rect){ 0, area.y, LCD_WIDTH, area.h };
    tile_size = width <= sizes[0] ? view.w / sizes[0]
                                  : 2 * view.w / ( 2 * sizes[0] + 1 );
}

static int farthest_scroll_x( void )
{
    return MAX( width * tile_size - view.w, 0 );
}

static int farthest_scroll_y( void )
{
    return MAX( height * tile_size - view.h, 0 );
}

static struct rect tile_rect( int x, int y )
{
    int left = MAX( view.w - width * tile_size, 0 ) / 2 - scroll_x;
    int top = MAX( view.h - height * tile_size, 0 ) / 2 - scroll_y;

    return (struct rect){ view.x + left + x * tile_size,
                          view.y + top + y * tile_size,
                          tile_size, tile_size };
}

/* false: there is no tile */
static bool find_tile( int pixel_x, int pixel_y, int *x, int *y )
{
    struct rect first = tile_rect( 0, 0 );

    if( !rect_contains( view, pixel_x, pixel_y ) ||
        pixel_x < first.x || pixel_y < first.y )
        return false;
    *x = ( pixel_x - first.x ) / tile_size;
    *y = ( pixel_y - first.y ) / tile_size;
    return *x < width && *y < height;
}

static void scroll_to( int x, int y )
{
    int old_x = scroll_x, old_y = scroll_y;

    x = MIN( MAX( x, 0 ), farthest_scroll_x() );
    y = MIN( MAX( y, 0 ), farthest_scroll_y() );
    ui_scroll_rect( view, old_x - x, old_y - y );
    scroll_x = x;
    scroll_y = y;
}

/* With a part of the next tile, if there is one */
static void show_cursor( void )
{
    int margin = tile_size / 2;
    int right = ( cursor_x + 1 ) * tile_size + margin - view.w;
    int bottom = ( cursor_y + 1 ) * tile_size + margin - view.h;

    cursor_shown = true;
    scroll_to( MAX( MIN( scroll_x, cursor_x * tile_size - margin ), right ),
               MAX( MIN( scroll_y, cursor_y * tile_size - margin ), bottom ) );
}

/* ---- drawing ---- */

static ui_color number_color( int number )
{
    static const ui_color hues[] = {
        0x2F86E6, 0x3FA535, 0xE0393E, 0x6F5BE0,
        0xE8820C, 0x14A098, 0xB44BD0, 0x808080,
    };

    return ui_mix( hues[number - 1], ui_colors.text, 15 );
}

static void share_colors( void )
{
    ui_color colors[8];

    for( int number = 1; number <= 8; number++ )
        colors[number - 1] = number_color( number );
    ui_use_colors( colors, ARRAYLEN( colors ) );
}

static void draw_flag( struct rect r )
{
    static const struct ui_stroke pole[] = { { 34, 20, 34, 82 } };
    static const struct ui_stroke cloth[] = {
        { 38, 24, 70, 37 }, { 70, 37, 38, 50 }, { 38, 32, 56, 37 },
        { 38, 42, 56, 37 },
    };

    ui_strokes( r, cloth, ARRAYLEN( cloth ), MAX( r.w / 8, 2 ),
                ui_colors.negative );
    ui_strokes( r, pole, ARRAYLEN( pole ), MAX( r.w / 12, 2 ),
                ui_colors.text );
}

static void draw_mine( struct rect r, ui_color color )
{
    static const struct ui_stroke spikes[] = {
        { 50, 16, 50, 84 }, { 16, 50, 84, 50 },
        { 27, 27, 73, 73 }, { 73, 27, 27, 73 },
    };

    ui_strokes( r, spikes, ARRAYLEN( spikes ), MAX( r.w / 14, 1 ), color );
    ui_circle( rect_mid_x( r ), rect_mid_y( r ), r.w / 4, color );
}

static void draw_number( struct rect r, int number )
{
    char digit[2] = { '0' + number, '\0' };

    ui_digits( rect_centered( r, r.w, r.h * 55 / 100 ), digit,
               number_color( number ), UI_CENTER );
}

static void draw_tile( struct rect r, const tile *t )
{
    struct rect face = rect_inset( r, 1, 1 );
    bool is_mine_shown = state == LOST && t->mine && !t->flag;

    if( t->known && t->mine )
        ui_fill_round( face, 4, ui_colors.negative );
    else if( !t->known )
        ui_fill_round( face, 4, ui_colors.surface_high );
    else
        ui_fill( (struct rect){ face.x, face.y, face.w + 1, face.h + 1 },
                 ui_colors.surface );
    if( is_mine_shown )
        draw_mine( face, t->known ? ui_colors.on_accent : ui_colors.text );
    else if( t->flag || ( state == WON && t->mine ) )
        draw_flag( face );
    else if( t->known && t->neighbors )
        draw_number( face, t->neighbors );
    if( state == LOST && t->flag && !t->mine )      /* a wrong one */
        ui_icon( face, UI_ICON_CLOSE, ui_colors.text );
}

/* A ring that grows from under the finger: the hold has worked */
static struct { struct ui_anim size; int x, y; } ring;

static struct rect ring_area( void )
{
    struct rect r = tile_rect( ring.x, ring.y );

    return rect_inset( r, -r.w * 3 / 2, -r.h * 3 / 2 );
}

static void show_ring( int x, int y )
{
    ring.x = x;
    ring.y = y;
    ui_anim_start( &ring.size, tile_size / 2, tile_size * 7 / 4, HZ * 35 / 100,
                   UI_EASE_OUT );
}

static void draw_ring( void )
{
    struct rect r = tile_rect( ring.x, ring.y );

    if( !ui_anim_running( &ring.size ) )
        return;
    ui_ring( rect_mid_x( r ), rect_mid_y( r ), ui_anim_value( &ring.size ), 4,
             minefield[ring.y][ring.x].flag ? ui_colors.negative
                                            : ui_colors.text_dim );
    ui_animate( rect_intersection( ring_area(), view ) );
}

static void draw_field( void )
{
    struct rect before = ui_clip( view );

    for( int y = 0; y < height; y++ )
        for( int x = 0; x < width; x++ )
            if( ui_visible( tile_rect( x, y ) ) )
                draw_tile( tile_rect( x, y ), &minefield[y][x] );
    if( cursor_shown )
        ui_outline_round( tile_rect( cursor_x, cursor_y ), 5, 3,
                          ui_colors.accent );
    draw_ring();
    ui_clip_restore( before );
}

static void write_title( char *title, size_t size )
{
    int minutes = seconds / 60, rest = seconds % 60;

    switch( state )
    {
        case UNTOUCHED:
            rb->strlcpy( title, ui_tr( MINES_NAME ), size );
            break;
        case PLAYING:
            rb->snprintf( title, size, ui_tr( MINES_LEFT ),
                          mine_num - count_flags(), minutes, rest );
            break;
        case WON:
            rb->snprintf( title, size, ui_tr( MINES_WON ), minutes, rest );
            break;
        case LOST:
            rb->snprintf( title, size, ui_tr( MINES_LOST ), minutes, rest );
            break;
    }
}

/* "C4, Flag": where the cursor is */
static void name_cursor_tile( void )
{
    const tile *t = &minefield[cursor_y][cursor_x];
    char name[32];
    int used = rb->snprintf( name, sizeof( name ), "%c%d", 'A' + cursor_x,
                             cursor_y + 1 );

    if( t->flag )
        rb->snprintf( name + used, sizeof( name ) - used, ", %s",
                      ui_tr( MINES_FLAG ) );
    else if( t->known )
        rb->snprintf( name + used, sizeof( name ) - used, ", %d",
                      t->neighbors );
    ui_name( ID_FIELD, name );
}

static void field_draw( void )
{
    const char *const labels[] = { ui_tr( MINES_OPEN ), ui_tr( MINES_FLAG ) };
    struct rect area = ui_screen_area();
    char title[48];

    lay_out();
    write_title( title, sizeof( title ) );
    ui_header( &area, title, true );
    ui_target( view, ID_FIELD );
    if( ui_is_read() )
        name_cursor_tile();
    if( ui_visible( view ) )
        draw_field();
    if( state >= WON )
        ui_button( switch_area, ui_tr( MINES_NEW_GAME ), UI_PRIMARY,
                   ID_NEW_GAME );
    else
        ui_segments( switch_area, labels, 2, tap_flags, ID_OPEN );
}

/* ---- playing ---- */

static void new_game( int columns, int mine_percent )
{
    width = columns;
    height = columns;
    percent = mine_percent;
    lay_out();
    if( columns == sizes[0] )           /* whole on the screen */
        height = MIN( height, view.h / tile_size );
    minesweeper_init();
    mine_num = 0;
    state = UNTOUCHED;
    seconds = 0;
    tap_flags = false;
    cursor_x = width / 2;
    cursor_y = height / 2;
    scroll_x = farthest_scroll_x() / 2;
    scroll_y = farthest_scroll_y() / 2;
    ui_redraw();
}

/* The mines that a tap at (x, y) set off: there, or beside a number */
static void show_exploded( int x, int y )
{
    for( int row = MAX( y - 1, 0 ); row <= MIN( y + 1, height - 1 ); row++ )
        for( int col = MAX( x - 1, 0 ); col <= MIN( x + 1, width - 1 ); col++ )
        {
            tile *t = &minefield[row][col];
            bool is_tapped = row == y && col == x;

            if( t->mine && !t->flag && ( is_tapped || !minefield[y][x].mine ) )
                t->known = 1;
        }
}

static void open_tile( int x, int y )
{
    if( state >= WON || minefield[y][x].flag )
        return;
    if( no_mines )
        minesweeper_putmines( percent, x, y );
    state = PLAYING;
    if( discover( y, x, true ) )
    {
        show_exploded( x, y );
        state = LOST;
        return;
    }
    tiles_left = count_tiles_left();
    if( tiles_left == mine_num )
        state = WON;
}

static void toggle_flag( int x, int y )
{
    if( state >= WON || minefield[y][x].known )
        return;
    minefield[y][x].flag = !minefield[y][x].flag;
    show_ring( x, y );
}

/* A number's neighbours are opened in either position of the switch */
static void tap_tile( int x, int y )
{
    if( tap_flags && !minefield[y][x].known )
        toggle_flag( x, y );
    else
        open_tile( x, y );
}

/* ---- the menu ---- */

static int choose( int title, const ui_text_id *names, int chosen )
{
    const char *options[3];

    ui_tr_all( options, names, ARRAYLEN( options ) );
    return ui_choose( ui_tr( title ), options, ARRAYLEN( options ), chosen );
}

/* true: a new game has begun */
static bool choose_field( void )
{
    int size = choose( MINES_FIELD, size_names, choice_of( sizes, width ) );
    if( size < 0 )
        return false;
    int amount = choose( MINES_MINES, amount_names,
                         choice_of( amounts, percent ) );
    if( amount < 0 )
        return false;
    new_game( sizes[size], amounts[amount] );
    return true;
}

static void open_menu( void )
{
    enum { RESUME, NEW_GAME, FIELD, ENTRIES };
    const char *const entries[ENTRIES] = {
        ui_tr( MINES_RESUME_GAME ), ui_tr( MINES_NEW_GAME ),
        ui_tr( MINES_FIELD_AND_MINES ),
    };
    int first = state == PLAYING ? RESUME : NEW_GAME, chosen;
    const struct ui_app_menu menu = {
        .title = ui_tr( MINES_NAME ), .entries = entries + first,
        .count = ENTRIES - first, .help = ui_tr( MINES_HELP ),
        .about = ui_tr( MINES_ABOUT ),
    };

    do
    {
        chosen = ui_app_menu( &menu );
        if( chosen >= 0 )
            chosen += first;
        if( chosen == NEW_GAME )
            new_game( width, percent );
    } while( chosen == FIELD && !choose_field() );
    share_colors();                     /* the appearance may have changed */
}

/* ---- events ---- */

static bool drag( const struct ui_event *event )
{
    static int from_x, from_y;

    if( event->type == UI_TOUCH_DOWN )
    {
        from_x = scroll_x;
        from_y = scroll_y;
        cursor_shown = false;
    }
    else if( rect_contains( view, event->start_x, event->start_y ) )
        scroll_to( from_x + event->start_x - event->x,
                   from_y + event->start_y - event->y );
    return false;                       /* scroll_to() redraws */
}

static void move_cursor( int across, int down )
{
    if( cursor_shown )
    {
        cursor_x = ( cursor_x + across + width ) % width;
        cursor_y = ( cursor_y + down + height ) % height;
    }
    show_cursor();
    ui_redraw();
}

static void activate( const struct ui_event *event )
{
    int x, y;

    if( event->target == ID_NEW_GAME )
        new_game( width, percent );
    else if( event->target != ID_FIELD )
        tap_flags = event->target == ID_FLAG;
    else if( find_tile( event->x, event->y, &x, &y ) )
    {
        cursor_x = x;
        cursor_y = y;
        if( event->type == UI_ACTIVATE_LONG )
            toggle_flag( x, y );
        else
            tap_tile( x, y );
    }
}

static bool field_event( const struct ui_event *event )
{
    switch( event->type )
    {
        case UI_TOUCH_DOWN:
        case UI_TOUCH_DRAG:
            return drag( event );
        case UI_ACTIVATE:
        case UI_ACTIVATE_LONG:
            activate( event );
            break;
        case UI_KEY_LEFT:
            move_cursor( -1, 0 );
            break;
        case UI_KEY_RIGHT:
            move_cursor( 1, 0 );
            break;
        case UI_KEY_UP:
            move_cursor( 0, -1 );
            break;
        case UI_KEY_DOWN:
            move_cursor( 0, 1 );
            break;
        case UI_KEY_SELECT:
            if( state >= WON )
                new_game( width, percent );
            else if( cursor_shown )
                open_tile( cursor_x, cursor_y );
            show_cursor();
            break;
        case UI_KEY_SELECT_LONG:
            show_cursor();
            toggle_flag( cursor_x, cursor_y );
            break;
        case UI_KEY_MENU:
            open_menu();
            break;
        default:
            return false;
    }
    return true;
}

static bool field_owns_drag( int x, int y )
{
    return x >= UI_BACK_EDGE && rect_contains( view, x, y ) &&
           farthest_scroll_x() > 0;
}

/* Once a second */
static void field_tick( void )
{
    if( state != PLAYING )
        return;
    seconds++;
    ui_redraw_rect( (struct rect){ 0, 0, LCD_WIDTH, ui_metrics.header } );
}

/* ---- what is kept ---- */

static struct { int version, width, height, percent, mines, state, seconds,
                    tap_flags, scroll_x, scroll_y; } kept;

enum { KEPT_VERSION = 1 };

static struct ui_saved saved = {
    .path = PLUGIN_GAMES_DATA_DIR "/minesweeper.sav",
    .parts = { { &kept, sizeof( kept ) },
               { minefield, sizeof( minefield ) } },
};

static bool kept_makes_sense( void )
{
    return kept.version == KEPT_VERSION &&
           kept.width >= sizes[0] && kept.width <= MAX_WIDTH &&
           kept.height >= 1 && kept.height <= MAX_HEIGHT &&
           kept.percent >= amounts[0] && kept.percent <= amounts[2] &&
           kept.state >= UNTOUCHED && kept.state <= LOST;
}

static void take_back_kept( void )
{
    if( !ui_saved_load( &saved ) || !kept_makes_sense() )
    {
        new_game( sizes[0], amounts[1] );
        return;
    }
    if( kept.state != PLAYING )         /* the same field again */
    {
        new_game( sizes[choice_of( sizes, kept.width )], kept.percent );
        return;
    }
    width = kept.width;
    height = kept.height;
    percent = kept.percent;
    mine_num = kept.mines;
    seconds = kept.seconds;
    tap_flags = kept.tap_flags;
    state = PLAYING;
    no_mines = false;
    tiles_left = count_tiles_left();
    lay_out();
    scroll_x = MIN( MAX( kept.scroll_x, 0 ), farthest_scroll_x() );
    scroll_y = MIN( MAX( kept.scroll_y, 0 ), farthest_scroll_y() );
}

static void leave( enum plugin_status status )
{
    (void)status;
    kept.version = KEPT_VERSION;
    kept.width = width;
    kept.height = height;
    kept.percent = percent;
    kept.mines = mine_num;
    kept.state = state;
    kept.seconds = seconds;
    kept.tap_flags = tap_flags;
    kept.scroll_x = scroll_x;
    kept.scroll_y = scroll_y;
    ui_saved_store( &saved );
}

static const struct ui_screen field_screen = {
    .name = "field", .enter = share_colors, .draw = field_draw,
    .event = field_event, .owns_drag = field_owns_drag,
    .tick = field_tick, .tick_hz = 1, .grid = true,
    UI_PAUSES_LOCKED(ui_always, NULL)
};

enum plugin_status plugin_start( const void *parameter )
{
    static const struct ui_app app = {
        .name = "minesweeper", .first = &field_screen, .leave = leave,
        .texts = &minesweeper_texts,
    };

    (void)parameter;
    rb->srand( *rb->current_tick );
    ui_theme_load();                    /* the layout needs its sizes */
    take_back_kept();
    return ui_run( &app );
}

#endif /* NATIVE_TOUCH */
