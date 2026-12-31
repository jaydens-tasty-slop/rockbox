/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2006 Antoine Cellerier <dionoea -at- videolan -dot- org>
 * Based on parts of rockpaint 0.45, Copyright (C) 2005 Eli Sherer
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

/**
 * TODO:
 *  - implement 2 layers with alpha colors
 *  - take brush width into account when drawing shapes
 *  - handle bigger than screen bitmaps
 */

#include "plugin.h"
#include "lib/pluginlib_bmp.h"
#include "lib/rgb_hsv.h"
#include "lib/playback_control.h"

#include "pluginbitmaps/rockpaint.h"
#include "pluginbitmaps/rockpaint_hsvrgb.h"

/* The finger is the brush where the plugin UI library is; everywhere else a
 * cursor is moved with keys (or the touch grid) */
#if defined(HAVE_TOUCHSCREEN) && defined(HAVE_MODERN_PLUGINS)
#define ROCKPAINT_TOUCH
#include "lib/ui/ui.h"
#include "lib/ui/ui_mirror.h"
#include "lang.h"
#include "plugintexts/rockpaint.h"
#include "plugintexts/rockpaint_english.h"
#endif


/***********************************************************************
 * Buttons
 ***********************************************************************/

#if CONFIG_KEYPAD == IRIVER_H300_PAD
#define ROCKPAINT_QUIT      BUTTON_OFF
#define ROCKPAINT_DRAW      BUTTON_SELECT
#define ROCKPAINT_MENU      BUTTON_ON
#define ROCKPAINT_TOOLBAR   BUTTON_REC
#define ROCKPAINT_TOOLBAR2  BUTTON_MODE
#define ROCKPAINT_UP        BUTTON_UP
#define ROCKPAINT_DOWN      BUTTON_DOWN
#define ROCKPAINT_LEFT      BUTTON_LEFT
#define ROCKPAINT_RIGHT     BUTTON_RIGHT

#elif (CONFIG_KEYPAD == IPOD_4G_PAD) || (CONFIG_KEYPAD == IPOD_3G_PAD) || \
      (CONFIG_KEYPAD == IPOD_1G2G_PAD)
#define ROCKPAINT_QUIT      ( ~BUTTON_MAIN )
#define ROCKPAINT_DRAW      BUTTON_SELECT
#define ROCKPAINT_MENU      ( BUTTON_SELECT | BUTTON_MENU )
#define ROCKPAINT_TOOLBAR   ( BUTTON_MENU | BUTTON_LEFT )
#define ROCKPAINT_TOOLBAR2  ( BUTTON_MENU | BUTTON_RIGHT )
#define ROCKPAINT_UP        BUTTON_MENU
#define ROCKPAINT_DOWN      BUTTON_PLAY
#define ROCKPAINT_LEFT      BUTTON_LEFT
#define ROCKPAINT_RIGHT     BUTTON_RIGHT

#elif ( CONFIG_KEYPAD == IAUDIO_X5M5_PAD )
#define ROCKPAINT_QUIT      BUTTON_POWER
#define ROCKPAINT_DRAW      BUTTON_SELECT
#define ROCKPAINT_MENU      BUTTON_PLAY
#define ROCKPAINT_TOOLBAR   BUTTON_REC
#define ROCKPAINT_TOOLBAR2  ( BUTTON_REC | BUTTON_LEFT )
#define ROCKPAINT_UP        BUTTON_UP
#define ROCKPAINT_DOWN      BUTTON_DOWN
#define ROCKPAINT_LEFT      BUTTON_LEFT
#define ROCKPAINT_RIGHT     BUTTON_RIGHT

#elif CONFIG_KEYPAD == GIGABEAT_PAD
#define ROCKPAINT_QUIT      BUTTON_POWER
#define ROCKPAINT_DRAW      BUTTON_SELECT
#define ROCKPAINT_MENU      BUTTON_MENU
#define ROCKPAINT_TOOLBAR   BUTTON_A
#define ROCKPAINT_TOOLBAR2  ( BUTTON_A | BUTTON_LEFT )
#define ROCKPAINT_UP        BUTTON_UP
#define ROCKPAINT_DOWN      BUTTON_DOWN
#define ROCKPAINT_LEFT      BUTTON_LEFT
#define ROCKPAINT_RIGHT     BUTTON_RIGHT

#elif (CONFIG_KEYPAD == SANSA_E200_PAD) || \
(CONFIG_KEYPAD == SANSA_C200_PAD)
#define ROCKPAINT_QUIT      BUTTON_POWER
#define ROCKPAINT_DRAW      BUTTON_SELECT
#define ROCKPAINT_MENU      ( BUTTON_SELECT | BUTTON_POWER )
#define ROCKPAINT_TOOLBAR   BUTTON_REC
#define ROCKPAINT_TOOLBAR2  ( BUTTON_REC | BUTTON_LEFT )
#define ROCKPAINT_UP        BUTTON_UP
#define ROCKPAINT_DOWN      BUTTON_DOWN
#define ROCKPAINT_LEFT      BUTTON_LEFT
#define ROCKPAINT_RIGHT     BUTTON_RIGHT

#elif (CONFIG_KEYPAD == SANSA_FUZE_PAD)
#define ROCKPAINT_QUIT      (BUTTON_HOME|BUTTON_REPEAT)
#define ROCKPAINT_DRAW      BUTTON_SELECT
#define ROCKPAINT_MENU      ( BUTTON_SELECT | BUTTON_DOWN )
#define ROCKPAINT_TOOLBAR   ( BUTTON_SELECT | BUTTON_LEFT )
#define ROCKPAINT_TOOLBAR2  ( BUTTON_SELECT | BUTTON_RIGHT )
#define ROCKPAINT_UP        BUTTON_UP
#define ROCKPAINT_DOWN      BUTTON_DOWN
#define ROCKPAINT_LEFT      BUTTON_LEFT
#define ROCKPAINT_RIGHT     BUTTON_RIGHT

#elif ( CONFIG_KEYPAD == IRIVER_H10_PAD )
#define ROCKPAINT_QUIT      BUTTON_POWER
#define ROCKPAINT_DRAW      BUTTON_FF
#define ROCKPAINT_MENU      BUTTON_PLAY
#define ROCKPAINT_TOOLBAR   BUTTON_REW
#define ROCKPAINT_TOOLBAR2  ( BUTTON_REW | BUTTON_LEFT )
#define ROCKPAINT_UP        BUTTON_SCROLL_UP
#define ROCKPAINT_DOWN      BUTTON_SCROLL_DOWN
#define ROCKPAINT_LEFT      BUTTON_LEFT
#define ROCKPAINT_RIGHT     BUTTON_RIGHT

#elif CONFIG_KEYPAD == GIGABEAT_S_PAD
#define ROCKPAINT_QUIT      BUTTON_BACK
#define ROCKPAINT_DRAW      BUTTON_SELECT
#define ROCKPAINT_MENU      BUTTON_MENU
#define ROCKPAINT_TOOLBAR   BUTTON_PLAY
#define ROCKPAINT_TOOLBAR2  ( BUTTON_PLAY | BUTTON_LEFT )
#define ROCKPAINT_UP        BUTTON_UP
#define ROCKPAINT_DOWN      BUTTON_DOWN
#define ROCKPAINT_LEFT      BUTTON_LEFT
#define ROCKPAINT_RIGHT     BUTTON_RIGHT

#elif ( CONFIG_KEYPAD == COWON_D2_PAD )
#define ROCKPAINT_QUIT      BUTTON_POWER
#define ROCKPAINT_MENU      BUTTON_MENU

#elif CONFIG_KEYPAD == CREATIVE_ZENXFI3_PAD
#define ROCKPAINT_QUIT      BUTTON_POWER
#define ROCKPAINT_DRAW      BUTTON_VOL_UP
#define ROCKPAINT_MENU      BUTTON_PLAY
#define ROCKPAINT_TOOLBAR   BUTTON_VOL_DOWN
#define ROCKPAINT_TOOLBAR2  ( BUTTON_VOL_DOWN | BUTTON_MENU )
#define ROCKPAINT_UP        BUTTON_UP
#define ROCKPAINT_DOWN      BUTTON_DOWN
#define ROCKPAINT_LEFT      BUTTON_BACK
#define ROCKPAINT_RIGHT     BUTTON_MENU

#elif CONFIG_KEYPAD == PHILIPS_HDD1630_PAD
#define ROCKPAINT_QUIT      BUTTON_POWER
#define ROCKPAINT_DRAW      BUTTON_SELECT
#define ROCKPAINT_MENU      BUTTON_MENU
#define ROCKPAINT_TOOLBAR   BUTTON_VIEW
#define ROCKPAINT_TOOLBAR2  BUTTON_PLAYLIST
#define ROCKPAINT_UP        BUTTON_UP
#define ROCKPAINT_DOWN      BUTTON_DOWN
#define ROCKPAINT_LEFT      BUTTON_LEFT
#define ROCKPAINT_RIGHT     BUTTON_RIGHT

#elif CONFIG_KEYPAD == PHILIPS_HDD6330_PAD
#define ROCKPAINT_QUIT      BUTTON_POWER
#define ROCKPAINT_DRAW      BUTTON_PLAY
#define ROCKPAINT_MENU      BUTTON_MENU
#define ROCKPAINT_TOOLBAR   BUTTON_PREV
#define ROCKPAINT_TOOLBAR2  BUTTON_NEXT
#define ROCKPAINT_UP        BUTTON_UP
#define ROCKPAINT_DOWN      BUTTON_DOWN
#define ROCKPAINT_LEFT      BUTTON_LEFT
#define ROCKPAINT_RIGHT     BUTTON_RIGHT

#elif CONFIG_KEYPAD == PHILIPS_SA9200_PAD
#define ROCKPAINT_QUIT      BUTTON_POWER
#define ROCKPAINT_DRAW      BUTTON_PLAY
#define ROCKPAINT_MENU      BUTTON_MENU
#define ROCKPAINT_TOOLBAR   BUTTON_RIGHT
#define ROCKPAINT_TOOLBAR2  BUTTON_LEFT
#define ROCKPAINT_UP        BUTTON_UP
#define ROCKPAINT_DOWN      BUTTON_DOWN
#define ROCKPAINT_LEFT      BUTTON_PREV
#define ROCKPAINT_RIGHT     BUTTON_NEXT

#elif CONFIG_KEYPAD == ONDAVX747_PAD
#define ROCKPAINT_QUIT      BUTTON_POWER
#define ROCKPAINT_MENU      BUTTON_MENU

#elif CONFIG_KEYPAD == TS28_PAD
#define ROCKPAINT_QUIT      BUTTON_BACK
#define ROCKPAINT_MENU      BUTTON_MENU

#elif ( CONFIG_KEYPAD == ONDAVX777_PAD )
#define ROCKPAINT_QUIT      BUTTON_POWER

#elif CONFIG_KEYPAD == MROBE500_PAD
#define ROCKPAINT_QUIT      BUTTON_POWER

#elif ( CONFIG_KEYPAD == SAMSUNG_YH92X_PAD )
#define ROCKPAINT_QUIT      ( BUTTON_REW | BUTTON_REPEAT )
#define ROCKPAINT_DRAW      BUTTON_PLAY
#define ROCKPAINT_MENU      ( BUTTON_REW | BUTTON_REL )
#define ROCKPAINT_TOOLBAR   BUTTON_FFWD
#define ROCKPAINT_TOOLBAR2  ( BUTTON_FFWD | BUTTON_LEFT )
#define ROCKPAINT_UP        BUTTON_UP
#define ROCKPAINT_DOWN      BUTTON_DOWN
#define ROCKPAINT_LEFT      BUTTON_LEFT
#define ROCKPAINT_RIGHT     BUTTON_RIGHT

#elif ( CONFIG_KEYPAD == SAMSUNG_YH820_PAD )
#define ROCKPAINT_QUIT      ( BUTTON_REW | BUTTON_REPEAT )
#define ROCKPAINT_DRAW      BUTTON_PLAY
#define ROCKPAINT_MENU      ( BUTTON_REW | BUTTON_REL )
#define ROCKPAINT_TOOLBAR   BUTTON_FFWD
#define ROCKPAINT_TOOLBAR2  BUTTON_REC
#define ROCKPAINT_UP        BUTTON_UP
#define ROCKPAINT_DOWN      BUTTON_DOWN
#define ROCKPAINT_LEFT      BUTTON_LEFT
#define ROCKPAINT_RIGHT     BUTTON_RIGHT

#elif CONFIG_KEYPAD == PBELL_VIBE500_PAD
#define ROCKPAINT_QUIT      BUTTON_REC
#define ROCKPAINT_DRAW      BUTTON_PLAY
#define ROCKPAINT_MENU      BUTTON_MENU
#define ROCKPAINT_TOOLBAR   BUTTON_OK
#define ROCKPAINT_TOOLBAR2  BUTTON_CANCEL
#define ROCKPAINT_UP        BUTTON_UP
#define ROCKPAINT_DOWN      BUTTON_DOWN
#define ROCKPAINT_LEFT      BUTTON_PREV
#define ROCKPAINT_RIGHT     BUTTON_NEXT

#elif CONFIG_KEYPAD == SANSA_FUZEPLUS_PAD
#define ROCKPAINT_QUIT      BUTTON_POWER
#define ROCKPAINT_DRAW      BUTTON_VOL_UP
#define ROCKPAINT_MENU      BUTTON_VOL_DOWN
#define ROCKPAINT_TOOLBAR   BUTTON_BOTTOMRIGHT
#define ROCKPAINT_TOOLBAR2  BUTTON_BOTTOMLEFT
#define ROCKPAINT_UP        BUTTON_UP
#define ROCKPAINT_DOWN      BUTTON_DOWN
#define ROCKPAINT_LEFT      BUTTON_LEFT
#define ROCKPAINT_RIGHT     BUTTON_RIGHT

#elif CONFIG_KEYPAD == SANSA_CLIP_PAD
#define ROCKPAINT_QUIT      BUTTON_POWER
#define ROCKPAINT_DRAW      BUTTON_SELECT
#define ROCKPAINT_MENU      BUTTON_HOME
#define ROCKPAINT_TOOLBAR   BUTTON_VOL_UP
#define ROCKPAINT_TOOLBAR2  BUTTON_VOL_DOWN
#define ROCKPAINT_UP        BUTTON_UP
#define ROCKPAINT_DOWN      BUTTON_DOWN
#define ROCKPAINT_LEFT      BUTTON_LEFT
#define ROCKPAINT_RIGHT     BUTTON_RIGHT

#elif CONFIG_KEYPAD == SANSA_CONNECT_PAD
#define ROCKPAINT_QUIT      BUTTON_POWER
#define ROCKPAINT_DRAW      BUTTON_SELECT
#define ROCKPAINT_MENU      BUTTON_VOL_DOWN
#define ROCKPAINT_TOOLBAR   BUTTON_PREV
#define ROCKPAINT_TOOLBAR2  BUTTON_NEXT
#define ROCKPAINT_UP        BUTTON_UP
#define ROCKPAINT_DOWN      BUTTON_DOWN
#define ROCKPAINT_LEFT      BUTTON_LEFT
#define ROCKPAINT_RIGHT     BUTTON_RIGHT

#elif CONFIG_KEYPAD == SAMSUNG_YPR0_PAD
#define ROCKPAINT_QUIT      BUTTON_BACK
#define ROCKPAINT_DRAW      BUTTON_SELECT
#define ROCKPAINT_MENU      BUTTON_MENU
#define ROCKPAINT_TOOLBAR   BUTTON_USER
#define ROCKPAINT_TOOLBAR2  ( BUTTON_USER | BUTTON_REPEAT )
#define ROCKPAINT_UP        BUTTON_UP
#define ROCKPAINT_DOWN      BUTTON_DOWN
#define ROCKPAINT_LEFT      BUTTON_LEFT
#define ROCKPAINT_RIGHT     BUTTON_RIGHT

#elif (CONFIG_KEYPAD == HM60X_PAD)
#define ROCKPAINT_QUIT      BUTTON_POWER
#define ROCKPAINT_DRAW      BUTTON_SELECT
#define ROCKPAINT_MENU      (BUTTON_POWER | BUTTON_SELECT)
#define ROCKPAINT_TOOLBAR   (BUTTON_POWER | BUTTON_UP)
#define ROCKPAINT_TOOLBAR2  (BUTTON_POWER | BUTTON_LEFT)
#define ROCKPAINT_UP        BUTTON_UP
#define ROCKPAINT_DOWN      BUTTON_DOWN
#define ROCKPAINT_LEFT      BUTTON_LEFT
#define ROCKPAINT_RIGHT     BUTTON_RIGHT

#elif (CONFIG_KEYPAD == HM801_PAD)
#define ROCKPAINT_QUIT      BUTTON_POWER
#define ROCKPAINT_DRAW      BUTTON_SELECT
#define ROCKPAINT_MENU      BUTTON_PLAY
#define ROCKPAINT_TOOLBAR   BUTTON_PREV
#define ROCKPAINT_TOOLBAR2  BUTTON_NEXT
#define ROCKPAINT_UP        BUTTON_UP
#define ROCKPAINT_DOWN      BUTTON_DOWN
#define ROCKPAINT_LEFT      BUTTON_LEFT
#define ROCKPAINT_RIGHT     BUTTON_RIGHT

#elif CONFIG_KEYPAD == SONY_NWZ_PAD
#define ROCKPAINT_QUIT        (BUTTON_BACK|BUTTON_REPEAT)
#define ROCKPAINT_DRAW        BUTTON_PLAY
#define ROCKPAINT_MENU        BUTTON_BACK
#define ROCKPAINT_UP          BUTTON_UP
#define ROCKPAINT_DOWN        BUTTON_DOWN
#define ROCKPAINT_LEFT        BUTTON_LEFT
#define ROCKPAINT_RIGHT       BUTTON_RIGHT
#define ROCKPAINT_TOOLBAR     BUTTON_POWER
#define ROCKPAINT_TOOLBAR2    (BUTTON_POWER|BUTTON_REPEAT)

#elif CONFIG_KEYPAD == CREATIVE_ZEN_PAD
#define ROCKPAINT_QUIT        BUTTON_BACK
#define ROCKPAINT_DRAW        BUTTON_SELECT
#define ROCKPAINT_MENU        BUTTON_MENU
#define ROCKPAINT_UP          BUTTON_UP
#define ROCKPAINT_DOWN        BUTTON_DOWN
#define ROCKPAINT_LEFT        BUTTON_LEFT
#define ROCKPAINT_RIGHT       BUTTON_RIGHT
#define ROCKPAINT_TOOLBAR     BUTTON_SHORTCUT
#define ROCKPAINT_TOOLBAR2    BUTTON_PLAYPAUSE

#elif ( CONFIG_KEYPAD == DX50_PAD )
#define ROCKPAINT_QUIT      (BUTTON_POWER|BUTTON_REL)

#elif CONFIG_KEYPAD == CREATIVE_ZENXFI2_PAD
#define ROCKPAINT_QUIT        BUTTON_POWER
#define ROCKPAINT_MENU        BUTTON_MENU

#elif CONFIG_KEYPAD == XDUOO_X3_PAD
#define ROCKPAINT_QUIT        BUTTON_POWER
#define ROCKPAINT_DRAW        BUTTON_PLAY
#define ROCKPAINT_MENU        (BUTTON_HOME | BUTTON_PWRALT)
#define ROCKPAINT_TOOLBAR     BUTTON_VOL_UP
#define ROCKPAINT_TOOLBAR2    BUTTON_VOL_DOWN
#define ROCKPAINT_UP          BUTTON_HOME
#define ROCKPAINT_DOWN        BUTTON_OPTION
#define ROCKPAINT_LEFT        BUTTON_PREV
#define ROCKPAINT_RIGHT       BUTTON_NEXT

#elif CONFIG_KEYPAD == XDUOO_X3II_PAD
#define ROCKPAINT_QUIT        BUTTON_POWER
#define ROCKPAINT_DRAW        BUTTON_PLAY
#define ROCKPAINT_MENU        (BUTTON_HOME | BUTTON_POWER)
#define ROCKPAINT_TOOLBAR     BUTTON_VOL_UP
#define ROCKPAINT_TOOLBAR2    BUTTON_VOL_DOWN
#define ROCKPAINT_UP          BUTTON_HOME
#define ROCKPAINT_DOWN        BUTTON_OPTION
#define ROCKPAINT_LEFT        BUTTON_PREV
#define ROCKPAINT_RIGHT       BUTTON_NEXT

#elif CONFIG_KEYPAD == XDUOO_X20_PAD
#define ROCKPAINT_QUIT        BUTTON_POWER
#define ROCKPAINT_DRAW        BUTTON_PLAY
#define ROCKPAINT_MENU        (BUTTON_HOME | BUTTON_POWER)
#define ROCKPAINT_TOOLBAR     BUTTON_VOL_UP
#define ROCKPAINT_TOOLBAR2    BUTTON_VOL_DOWN
#define ROCKPAINT_UP          BUTTON_HOME
#define ROCKPAINT_DOWN        BUTTON_OPTION
#define ROCKPAINT_LEFT        BUTTON_PREV
#define ROCKPAINT_RIGHT       BUTTON_NEXT

#elif CONFIG_KEYPAD == IHIFI_770_PAD
#define ROCKPAINT_QUIT        BUTTON_POWER
#define ROCKPAINT_DRAW        BUTTON_PLAY
#define ROCKPAINT_MENU        (BUTTON_HOME | BUTTON_POWER)
#define ROCKPAINT_TOOLBAR     BUTTON_VOL_UP
#define ROCKPAINT_TOOLBAR2    (BUTTON_VOL_UP | BUTTON_POWER)
#define ROCKPAINT_UP          BUTTON_PREV
#define ROCKPAINT_DOWN        BUTTON_NEXT
#define ROCKPAINT_LEFT        BUTTON_HOME
#define ROCKPAINT_RIGHT       BUTTON_VOL_DOWN

#elif CONFIG_KEYPAD == IHIFI_800_PAD
#define ROCKPAINT_QUIT        BUTTON_POWER
#define ROCKPAINT_DRAW        BUTTON_PLAY
#define ROCKPAINT_MENU        (BUTTON_HOME | BUTTON_POWER)
#define ROCKPAINT_TOOLBAR     BUTTON_VOL_UP
#define ROCKPAINT_TOOLBAR2    (BUTTON_VOL_UP | BUTTON_POWER)
#define ROCKPAINT_UP          BUTTON_PREV
#define ROCKPAINT_DOWN        BUTTON_NEXT
#define ROCKPAINT_LEFT        BUTTON_HOME
#define ROCKPAINT_RIGHT       BUTTON_VOL_DOWN

#elif CONFIG_KEYPAD == FIIO_M3K_PAD
#define ROCKPAINT_QUIT      BUTTON_POWER
#define ROCKPAINT_DRAW      BUTTON_SELECT
#define ROCKPAINT_MENU      BUTTON_MENU
#define ROCKPAINT_TOOLBAR   BUTTON_VOL_UP
#define ROCKPAINT_TOOLBAR2  BUTTON_VOL_DOWN
#define ROCKPAINT_UP        BUTTON_UP
#define ROCKPAINT_DOWN      BUTTON_DOWN
#define ROCKPAINT_LEFT      BUTTON_LEFT
#define ROCKPAINT_RIGHT     BUTTON_RIGHT

#elif CONFIG_KEYPAD == SHANLING_Q1_PAD || CONFIG_KEYPAD == HIBY_R3PROII_PAD || CONFIG_KEYPAD == HIDIZS_AP80MAX_PAD
/* use touchscreen */

#elif CONFIG_KEYPAD == EROSQ_PAD
#define ROCKPAINT_QUIT      BUTTON_POWER
#define ROCKPAINT_DRAW      BUTTON_PLAY
#define ROCKPAINT_MENU      BUTTON_MENU
#define ROCKPAINT_TOOLBAR   BUTTON_VOL_UP
#define ROCKPAINT_TOOLBAR2  BUTTON_VOL_DOWN
#define ROCKPAINT_UP        BUTTON_PREV
#define ROCKPAINT_DOWN      BUTTON_NEXT
#define ROCKPAINT_LEFT      BUTTON_SCROLL_BACK
#define ROCKPAINT_RIGHT     BUTTON_SCROLL_FWD

#elif CONFIG_KEYPAD == AGPTEK_ROCKER_PAD
#define ROCKPAINT_QUIT      BUTTON_POWER
#define ROCKPAINT_DRAW      BUTTON_SELECT
#define ROCKPAINT_MENU      (BUTTON_POWER|BUTTON_SELECT)
#define ROCKPAINT_TOOLBAR   BUTTON_VOLUP
#define ROCKPAINT_TOOLBAR2  BUTTON_VOLDOWN
#define ROCKPAINT_UP        BUTTON_UP
#define ROCKPAINT_DOWN      BUTTON_DOWN
#define ROCKPAINT_LEFT      BUTTON_LEFT
#define ROCKPAINT_RIGHT     BUTTON_RIGHT

#elif CONFIG_KEYPAD == MA_PAD
#define ROCKPAINT_QUIT      BUTTON_BACK
#define ROCKPAINT_DRAW      BUTTON_PLAY
#define ROCKPAINT_MENU      BUTTON_MENU
#define ROCKPAINT_TOOLBAR   (BUTTON_MENU|BUTTON_UP)
#define ROCKPAINT_TOOLBAR2  (BUTTON_MENU|BUTTON_DOWN)
#define ROCKPAINT_UP        BUTTON_UP
#define ROCKPAINT_DOWN      BUTTON_DOWN
#define ROCKPAINT_LEFT      BUTTON_LEFT
#define ROCKPAINT_RIGHT     BUTTON_RIGHT

#elif CONFIG_KEYPAD == RG_NANO_PAD
#define ROCKPAINT_QUIT      BUTTON_START
#define ROCKPAINT_DRAW      BUTTON_A
#define ROCKPAINT_MENU      BUTTON_B
#define ROCKPAINT_TOOLBAR   BUTTON_X
#define ROCKPAINT_TOOLBAR2  BUTTON_Y
#define ROCKPAINT_UP        BUTTON_UP
#define ROCKPAINT_DOWN      BUTTON_DOWN
#define ROCKPAINT_LEFT      BUTTON_LEFT
#define ROCKPAINT_RIGHT     BUTTON_RIGHT

#elif CONFIG_KEYPAD == N3DS_PAD
#define ROCKPAINT_QUIT      BUTTON_BACK
#define ROCKPAINT_DRAW      BUTTON_SELECT
#define ROCKPAINT_MENU      BUTTON_MENU
#define ROCKPAINT_TOOLBAR   BUTTON_USER
#define ROCKPAINT_TOOLBAR2  ( BUTTON_USER | BUTTON_REPEAT )
#define ROCKPAINT_UP        BUTTON_UP
#define ROCKPAINT_DOWN      BUTTON_DOWN
#define ROCKPAINT_LEFT      BUTTON_LEFT
#define ROCKPAINT_RIGHT     BUTTON_RIGHT

#elif CONFIG_KEYPAD == ECHO_R1_PAD
#define ROCKPAINT_QUIT      BUTTON_POWER
#define ROCKPAINT_DRAW      BUTTON_A
#define ROCKPAINT_MENU      BUTTON_B
#define ROCKPAINT_TOOLBAR   BUTTON_X
#define ROCKPAINT_TOOLBAR2  BUTTON_Y
#define ROCKPAINT_UP        BUTTON_UP
#define ROCKPAINT_DOWN      BUTTON_DOWN
#define ROCKPAINT_LEFT      BUTTON_LEFT
#define ROCKPAINT_RIGHT     BUTTON_RIGHT

#elif CONFIG_KEYPAD == YP3_PAD
/* SELECT draws on press (and SELECT|REPEAT finishes a curve), so the
   other functions are SELECT chords */
#ifdef TS17_LARK
/* The TS17's ring and centre share one ladder, so no ring chord can be
 * pressed there: vol+ (which can be held with a ring key) takes SELECT's
 * place in chords and a tap of on/off is pause/menu. */
#define ROCKPAINT_QUIT      ( ~BUTTON_MAIN )
#define ROCKPAINT_DRAW      BUTTON_VOL_UP
#define ROCKPAINT_MENU      BUTTON_POWER
#define ROCKPAINT_TOOLBAR   BUTTON_SELECT
#define ROCKPAINT_TOOLBAR2  BUTTON_VOL_DOWN
#else
#define ROCKPAINT_QUIT      ( BUTTON_SELECT | BUTTON_LEFT )
#define ROCKPAINT_DRAW      BUTTON_SELECT
#define ROCKPAINT_MENU      ( BUTTON_SELECT | BUTTON_UP )
#define ROCKPAINT_TOOLBAR   ( BUTTON_SELECT | BUTTON_RIGHT )
#define ROCKPAINT_TOOLBAR2  ( BUTTON_SELECT | BUTTON_DOWN )
#endif
#define ROCKPAINT_UP        BUTTON_UP
#define ROCKPAINT_DOWN      BUTTON_DOWN
#define ROCKPAINT_LEFT      BUTTON_LEFT
#define ROCKPAINT_RIGHT     BUTTON_RIGHT

#elif CONFIG_KEYPAD == PSP_PAD
#define ROCKPAINT_QUIT      BUTTON_BACK
#define ROCKPAINT_DRAW      BUTTON_SELECT
#define ROCKPAINT_MENU      BUTTON_MENU
#define ROCKPAINT_TOOLBAR   BUTTON_USER
#define ROCKPAINT_TOOLBAR2  ( BUTTON_USER | BUTTON_REPEAT )
#define ROCKPAINT_UP        BUTTON_UP
#define ROCKPAINT_DOWN      BUTTON_DOWN
#define ROCKPAINT_LEFT      BUTTON_LEFT
#define ROCKPAINT_RIGHT     BUTTON_RIGHT

#else
#error "Please define keys for this keypad"
#endif

#ifdef HAVE_TOUCHSCREEN
#ifndef ROCKPAINT_QUIT
#define ROCKPAINT_QUIT      BUTTON_TOPLEFT
#endif
#ifndef ROCKPAINT_DRAW
#define ROCKPAINT_DRAW      BUTTON_CENTER
#endif
#ifndef ROCKPAINT_MENU
#define ROCKPAINT_MENU      BUTTON_TOPRIGHT
#endif
#ifndef ROCKPAINT_TOOLBAR
#define ROCKPAINT_TOOLBAR   BUTTON_BOTTOMLEFT
#endif
#ifndef ROCKPAINT_TOOLBAR2
#define ROCKPAINT_TOOLBAR2  BUTTON_BOTTOMRIGHT
#endif
#ifndef ROCKPAINT_UP
#define ROCKPAINT_UP        BUTTON_TOPMIDDLE
#endif
#ifndef ROCKPAINT_DOWN
#define ROCKPAINT_DOWN      BUTTON_BOTTOMMIDDLE
#endif
#ifndef ROCKPAINT_LEFT
#define ROCKPAINT_LEFT      BUTTON_MIDLEFT
#endif
#ifndef ROCKPAINT_RIGHT
#define ROCKPAINT_RIGHT     BUTTON_MIDRIGHT
#endif
#endif

#ifdef HAVE_PAD_BUTTONS
/* game controller: A draws, B and PS quit, Options menu, Y and X toolbars */
#define ROCKPAINT_PAD_DRAW      BUTTON_PAD_A
#define ROCKPAINT_PAD_QUIT      BUTTON_PAD_B
#define ROCKPAINT_PAD_QUIT2     BUTTON_PAD_HOME
#define ROCKPAINT_PAD_MENU      BUTTON_PAD_MENU
#define ROCKPAINT_PAD_TOOLBAR   BUTTON_PAD_Y
#define ROCKPAINT_PAD_TOOLBAR2  BUTTON_PAD_X
#endif

/***********************************************************************
 * Palette Default Colors
 ***********************************************************************/
#define COLOR_BLACK        LCD_RGBPACK(0,0,0)
#define COLOR_WHITE        LCD_RGBPACK(255,255,255)
#define COLOR_DARKGRAY     LCD_RGBPACK(128,128,128)
#define COLOR_LIGHTGRAY    LCD_RGBPACK(192,192,192)
#define COLOR_RED          LCD_RGBPACK(128,0,0)
#define COLOR_LIGHTRED     LCD_RGBPACK(255,0,0)
#define COLOR_DARKYELLOW   LCD_RGBPACK(128,128,0)
#define COLOR_YELLOW       LCD_RGBPACK(255,255,0)
#define COLOR_GREEN        LCD_RGBPACK(0,128,0)
#define COLOR_LIGHTGREN    LCD_RGBPACK(0,255,0)
#define COLOR_CYAN         LCD_RGBPACK(0,128,128)
#define COLOR_LIGHTCYAN    LCD_RGBPACK(0,255,255)
#define COLOR_BLUE         LCD_RGBPACK(0,0,128)
#define COLOR_LIGHTBLUE    LCD_RGBPACK(0,0,255)
#define COLOR_PURPLE       LCD_RGBPACK(128,0,128)
#define COLOR_PINK         LCD_RGBPACK(255,0,255)
#define COLOR_BROWN        LCD_RGBPACK(128,64,0)
#define COLOR_LIGHTBROWN   LCD_RGBPACK(255,128,64)

/***********************************************************************
 * Program Colors
 ***********************************************************************/
#define ROCKPAINT_PALETTE       LCD_RGBPACK(0,64,128)
#define ROCKPAINT_SELECTED      LCD_RGBPACK(128,192,255)

#define ROWS    LCD_HEIGHT
#define COLS    LCD_WIDTH

/**
 * Toolbar positioning stuff ... don't read this unless you really need to
 *
 * TB Toolbar
 * SP Separator
 * SC Selected Color
 * PL Palette
 * TL Tools
 */

/* Separator sizes */
#define TB_SP_MARGIN 3
#define TB_SP_WIDTH (2+2*TB_SP_MARGIN)

/* Selected color sizes */
#define TB_SC_SIZE 12

/* Palette sizes */
#define TB_PL_COLOR_SIZE 7
#define TB_PL_COLOR_SPACING 2
#define TB_PL_WIDTH ( 9 * TB_PL_COLOR_SIZE + 8 * TB_PL_COLOR_SPACING )
#define TB_PL_HEIGHT ( TB_PL_COLOR_SIZE * 2 + TB_PL_COLOR_SPACING )

/* Tools sizes */
#define TB_TL_SIZE 8
#define TB_TL_SPACING 2
#define TB_TL_WIDTH ( 7 * ( TB_TL_SIZE + TB_TL_SPACING ) - TB_TL_SPACING )
#define TB_TL_HEIGHT ( 2 * TB_TL_SIZE + TB_TL_SPACING )

/* Menu button size ... gruik */
#define TB_MENU_MIN_WIDTH 30

/* Selected colors position */
#define TB_SC_FG_TOP 2
#define TB_SC_FG_LEFT 2
#define TB_SC_BG_TOP (TB_SC_FG_TOP+TB_PL_COLOR_SIZE*2+TB_PL_COLOR_SPACING-TB_SC_SIZE)
#define TB_SC_BG_LEFT (TB_SC_FG_LEFT+TB_PL_COLOR_SIZE*2+TB_PL_COLOR_SPACING-TB_SC_SIZE)

/* Palette position */
#define TB_PL_TOP TB_SC_FG_TOP
#define TB_PL_LEFT (TB_SC_BG_LEFT + TB_SC_SIZE + TB_PL_COLOR_SPACING)

/* Tools position */
#define TB_TL_TOP TB_SC_FG_TOP
#define TB_TL_LEFT ( TB_PL_LEFT + TB_PL_WIDTH-1 + TB_SP_WIDTH )

#if TB_TL_LEFT + TB_TL_WIDTH + TB_MENU_MIN_WIDTH >= LCD_WIDTH
#undef TB_TL_TOP
#undef TB_TL_LEFT
#define TB_TL_TOP ( TB_PL_TOP + TB_PL_HEIGHT + 4 )
#define TB_TL_LEFT TB_SC_FG_LEFT
#endif

/* Menu button position */
#define TB_MENU_TOP ( TB_TL_TOP + (TB_TL_HEIGHT-8)/2 )
#define TB_MENU_LEFT ( TB_TL_LEFT + TB_TL_WIDTH-1 + TB_SP_WIDTH )

#define TB_HEIGHT ( TB_TL_TOP + TB_TL_HEIGHT + 1 )


static void draw_pixel(int x,int y);
static void draw_line( int x1, int y1, int x2, int y2 );
static void draw_rect( int x1, int y1, int x2, int y2 );
static void restore_screen(void);
static void clear_drawing(void);
#ifndef ROCKPAINT_TOUCH
static void draw_rect_full( int x1, int y1, int x2, int y2 );
static void draw_toolbars(bool update);
static void inv_cursor(bool update);
static void reset_tool(void);
static void goto_menu(void);
#endif
static int load_bitmap( const char *filename );
static int save_bitmap( char *filename );

/***********************************************************************
 * Global variables
 ***********************************************************************/

static int drawcolor=0; /* Current color (in palette) */
static int bgdrawcolor=9; /* Current background color (in palette) */
static int img_height = ROWS;
static int img_width = COLS;
#ifndef ROCKPAINT_TOUCH
bool isbg = false; /* gruik ugly hack alert */

static int preview=false; /* Is preview mode on ? */

/* TODO: clean this up */
static int x=0, y=0; /* cursor position */
static int prev_x=-1, prev_y=-1; /* previous saved cursor position */
static int prev_x2=-1, prev_y2=-1;
static int prev_x3=-1, prev_y3=-1;
#endif /* ROCKPAINT_TOUCH */

static int bsize=1; /* brush size */
#ifndef ROCKPAINT_TOUCH
static int bspeed=1; /* brush speed */
#endif

enum Tools { Brush = 0, /* Regular brush */
             Fill = 1, /* Fill a shape with current color */
             SelectRectangle = 2,
             ColorPicker = 3, /* Pick a color */
             Line = 4, /* Draw a line between two points */
             Unused = 5, /* THIS IS UNUSED ... */
             Curve = 6,
             Text = 7,
             Rectangle = 8, /* Draw a rectangle */
             RectangleFull = 9,
             Oval = 10, /* Draw an oval */
             OvalFull = 11,
             LinearGradient = 12,
             RadialGradient = 13,
#ifdef ROCKPAINT_TOUCH
             Eraser = 14,
#endif
           };

enum States { State0 = 0, /* initial state */
              State1,
              State2,
              State3,
            };

enum Tools tool = Brush;
#ifndef ROCKPAINT_TOUCH
enum States state = State0;

static bool quit=false;
#endif
static int gridsize=0;

#ifdef ROCKPAINT_TOUCH
static fb_data rp_colors[20] = /* the last two: mixed by the user */
#else
static fb_data rp_colors[18] =
#endif
{
    COLOR_BLACK, COLOR_DARKGRAY, COLOR_RED, COLOR_DARKYELLOW,
    COLOR_GREEN, COLOR_CYAN, COLOR_BLUE, COLOR_PURPLE, COLOR_BROWN,
    COLOR_WHITE, COLOR_LIGHTGRAY, COLOR_LIGHTRED, COLOR_YELLOW,
    COLOR_LIGHTGREN, COLOR_LIGHTCYAN, COLOR_LIGHTBLUE, COLOR_PINK,
    COLOR_LIGHTBROWN
};

#ifdef ROCKPAINT_TOUCH
static fb_data *save_buffer; /* buffer->picture */
#else
static fb_data save_buffer[ ROWS*COLS ];
#endif

#ifndef ROCKPAINT_TOUCH
struct tool_func {
    void (*state_func)(void);
    void (*preview_func)(void);
};

struct incdec_ctx {
    int max;
    int step[2];
    bool wrap;
};
struct incdec_ctx incdec_x = { COLS, { 1, 4}, true };
struct incdec_ctx incdec_y = { ROWS, { 1, 4}, true };
#endif /* ROCKPAINT_TOUCH */

/* Maximum string size allowed for the text tool */
#define MAX_TEXT 256

#ifdef ROCKPAINT_TOUCH
union buf
{
    struct
    {
        /* The picture before the last change: for undo, for shapes that
         * follow the finger, and to move and turn parts of the picture */
        fb_data clipboard[ ROWS*COLS ];
        fb_data picture[ ROWS*COLS ];
        /* a bit for each pixel that is to be filled */
        unsigned char region[ ROWS ][ (COLS+7)/8 ];
    };
};
#else
union buf
{
    /* Used by fill and gradient algorithms */
    struct
    {
        short x;
        short y;
    } coord[ ROWS*COLS ];

    /* Used by bezier curve algorithms */
    struct
    {
        short x1, y1;
        short x2, y2;
        short x3, y3;
        short x4, y4;
        short depth;
    } bezier[ (ROWS*COLS)/5 ]; /* We have 4.5 times more data per struct
                                * than coord ... so we divide to take
                                * less memory. */

    /* Used to cut/copy/paste data */
    fb_data clipboard[ ROWS*COLS ];

    /* Used for text mode */
    struct
    {
        char text[MAX_TEXT];
        char font[MAX_PATH];
        bool initialized;
        size_t cache_used;
        /* fonts from cache_first to cache_last are stored. */
        int cache_first;
        int cache_last;
        /* save these so that cache can be re-used next time. */
        int fvi;
        int si;
    } text;
};
#endif

#ifdef ROCKPAINT_TOUCH
static int text_font = FONT_UI; /* the text tool's */
#endif

static union buf *buffer;
static bool audio_buf = false;

/* Current filename */
static char filename[MAX_PATH];

#ifndef ROCKPAINT_TOUCH
static bool incdec_value(int *pval, struct incdec_ctx *ctx, bool inc, bool bigstep)
{
    bool of = true;
    int step = ctx->step[bigstep?1:0];
    step = inc?step: -step;
    *pval += step;
    if (ctx->wrap)
    {
        if (*pval < 0) *pval += ctx->max;
        else if (*pval >= ctx->max) *pval -= ctx->max;
        else of = false;
    }
    else
    {
        if (*pval < 0) *pval = 0;
        else if (*pval > ctx->max) *pval = ctx->max;
        else of = false;
    }
    return of;
}
#endif /* ROCKPAINT_TOUCH */

/***********************************************************************
 * Offscreen buffer/Text/Fonts handling
 *
 * Parts of code taken from firmware/drivers/lcd-16bit.c
 ***********************************************************************/
static void buffer_mono_bitmap_part(
                              fb_data *buf, int buf_width, int buf_height,
                              const unsigned char *src, int src_x, int src_y,
                              int stride, int x, int y, int width, int height )
/* this function only draws the foreground part of the bitmap */
{
    const unsigned char *src_end;
    fb_data *dst, *dst_end;
    unsigned fgcolor = rb->lcd_get_foreground();

    /* nothing to draw? */
    if( ( width <= 0 ) || ( height <= 0 ) || ( x >= buf_width )
        || ( y >= buf_height ) || ( x + width <= 0 ) || ( y + height <= 0 ) )
        return;

    /* clipping */
    if( x < 0 )
    {
        width += x;
        src_x -= x;
        x = 0;
    }
    if( y < 0 )
    {
        height += y;
        src_y -= y;
        y = 0;
    }
    if( x + width > buf_width )
        width = buf_width - x;
    if( y + height > buf_height )
        height = buf_height - y;

    src += stride * (src_y >> 3) + src_x; /* move starting point */
    src_y &= 7;
    src_end = src + width;

    dst = buf + y*buf_width + x;

    do
    {
        const unsigned char *src_col = src++;
        unsigned data = *src_col >> src_y;
        fb_data *dst_col = dst++;
        int numbits = 8 - src_y;

        dst_end = dst_col + height * buf_width;
        do
        {
            if( data & 0x01 )
                *dst_col = fgcolor; /* FIXME ? */

            dst_col += buf_width;

            data >>= 1;
            if( --numbits == 0 )
            {
                src_col += stride;
                data = *src_col;
                numbits = 8;
            }
        } while( dst_col < dst_end );
    } while( src < src_end );
}

/* draw alpha bitmap for anti-alias font */
#define ALPHA_COLOR_FONT_DEPTH 2
#define ALPHA_COLOR_LOOKUP_SHIFT (1 << ALPHA_COLOR_FONT_DEPTH)
#define ALPHA_COLOR_LOOKUP_SIZE ((1 << ALPHA_COLOR_LOOKUP_SHIFT) - 1)
#define ALPHA_COLOR_PIXEL_PER_BYTE (8 >> ALPHA_COLOR_FONT_DEPTH)
#define ALPHA_COLOR_PIXEL_PER_WORD (32 >> ALPHA_COLOR_FONT_DEPTH)
#ifdef CPU_ARM
#define BLEND_INIT do {} while (0)
#define BLEND_START(acc, color, alpha) \
    asm volatile("mul %0, %1, %2" : "=&r" (acc) : "r" (color), "r" (alpha))
#define BLEND_CONT(acc, color, alpha) \
    asm volatile("mla %0, %1, %2, %0" : "+&r" (acc) : "r" (color), "r" (alpha))
#define BLEND_OUT(acc) do {} while (0)
#elif defined(CPU_COLDFIRE)
#define ALPHA_BITMAP_READ_WORDS
#define BLEND_INIT coldfire_set_macsr(EMAC_UNSIGNED)
#define BLEND_START(acc, color, alpha) \
    asm volatile("mac.l %0, %1, %%acc0" :: "%d" (color), "d" (alpha))
#define BLEND_CONT BLEND_START
#define BLEND_OUT(acc) asm volatile("movclr.l %%acc0, %0" : "=d" (acc))
#else
#define BLEND_INIT do {} while (0)
#define BLEND_START(acc, color, alpha) ((acc) = (color) * (alpha))
#define BLEND_CONT(acc, color, alpha) ((acc) += (color) * (alpha))
#define BLEND_OUT(acc) do {} while (0)
#endif

/* Blend the given two colors */
static inline unsigned blend_two_colors(unsigned c1, unsigned c2, unsigned a)
{
    a += a >> (ALPHA_COLOR_LOOKUP_SHIFT - 1);
#if (LCD_PIXELFORMAT == RGB565SWAPPED)
    c1 = swap16(c1);
    c2 = swap16(c2);
#endif
    unsigned c1l = (c1 | (c1 << 16)) & 0x07e0f81f;
    unsigned c2l = (c2 | (c2 << 16)) & 0x07e0f81f;
    unsigned p;
    BLEND_START(p, c1l, a);
    BLEND_CONT(p, c2l, ALPHA_COLOR_LOOKUP_SIZE + 1 - a);
    BLEND_OUT(p);
    p = (p >> ALPHA_COLOR_LOOKUP_SHIFT) & 0x07e0f81f;
    p |= (p >> 16);
#if (LCD_PIXELFORMAT == RGB565SWAPPED)
    return swap16(p);
#else
    return p;
#endif
}

static void buffer_alpha_bitmap_part(
                              fb_data *buf, int buf_width, int buf_height,
                              const unsigned char *src, int src_x, int src_y,
                              int stride, int x, int y, int width, int height )
{
    fb_data *dst;
    unsigned fg_pattern = rb->lcd_get_foreground();

    /* nothing to draw? */
    if ((width <= 0) || (height <= 0) || (x >= buf_width) ||
         (y >= buf_height) || (x + width <= 0) || (y + height <= 0))
        return;

    /* initialize blending */
    BLEND_INIT;

    /* clipping */
    if (x < 0)
    {
        width += x;
        src_x -= x;
        x = 0;
    }
    if (y < 0)
    {
        height += y;
        src_y -= y;
        y = 0;
    }
    if (x + width > buf_width)
        width = buf_width - x;
    if (y + height > buf_height)
        height = buf_height - y;

    dst = buf + y*buf_width + x;

    int col, row = height;
    unsigned data, pixels;
    unsigned skip_end = (stride - width);
    unsigned skip_start = src_y * stride + src_x;

#ifdef ALPHA_BITMAP_READ_WORDS
    uint32_t *src_w = (uint32_t *)((uintptr_t)src & ~3);
    skip_start += ALPHA_COLOR_PIXEL_PER_BYTE * ((uintptr_t)src & 3);
    src_w += skip_start / ALPHA_COLOR_PIXEL_PER_WORD;
    data = letoh32(*src_w++);
#else
    src += skip_start / ALPHA_COLOR_PIXEL_PER_BYTE;
    data = *src;
#endif
    pixels = skip_start % ALPHA_COLOR_PIXEL_PER_WORD;
    data >>= pixels * ALPHA_COLOR_LOOKUP_SHIFT;
#ifdef ALPHA_BITMAP_READ_WORDS
    pixels = 8 - pixels;
#endif

    do
    {
        col = width;
#ifdef ALPHA_BITMAP_READ_WORDS
#define UPDATE_SRC_ALPHA    do { \
            if (--pixels) \
                data >>= ALPHA_COLOR_LOOKUP_SHIFT; \
            else \
            { \
                data = letoh32(*src_w++); \
                pixels = ALPHA_COLOR_PIXEL_PER_WORD; \
            } \
        } while (0)
#elif ALPHA_COLOR_PIXEL_PER_BYTE == 2
#define UPDATE_SRC_ALPHA    do { \
            if (pixels ^= 1) \
                data >>= ALPHA_COLOR_LOOKUP_SHIFT; \
            else \
                data = *(++src); \
        } while (0)
#else
#define UPDATE_SRC_ALPHA    do { \
            if (pixels = (++pixels % ALPHA_COLOR_PIXEL_PER_BYTE)) \
                data >>= ALPHA_COLOR_LOOKUP_SHIFT; \
            else \
                data = *(++src); \
        } while (0)
#endif

        do
        {
            *dst=blend_two_colors(*dst, fg_pattern,
                                  data & ALPHA_COLOR_LOOKUP_SIZE );
            dst++;
            UPDATE_SRC_ALPHA;
        }
        while (--col);
#ifdef ALPHA_BITMAP_READ_WORDS
        if (skip_end < pixels)
        {
            pixels -= skip_end;
            data >>= skip_end * ALPHA_COLOR_LOOKUP_SHIFT;
        } else {
            pixels = skip_end - pixels;
            src_w += pixels / ALPHA_COLOR_PIXEL_PER_WORD;
            pixels %= ALPHA_COLOR_PIXEL_PER_WORD;
            data = letoh32(*src_w++);
            data >>= pixels * ALPHA_COLOR_LOOKUP_SHIFT;
            pixels = 8 - pixels;
        }
#else
        if (skip_end)
        {
            pixels += skip_end;
            if (pixels >= ALPHA_COLOR_PIXEL_PER_BYTE)
            {
                src += pixels / ALPHA_COLOR_PIXEL_PER_BYTE;
                pixels %= ALPHA_COLOR_PIXEL_PER_BYTE;
                data = *src;
                data >>= pixels * ALPHA_COLOR_LOOKUP_SHIFT;
            } else
                data >>= skip_end * ALPHA_COLOR_LOOKUP_SHIFT;
        }
#endif
        dst += LCD_WIDTH - width;
    } while (--row);
}

static void buffer_putsxyofs( fb_data *buf, int buf_width, int buf_height,
                              int x, int y, int ofs, const unsigned char *str )
{
    ucschar_t ch;
    ucschar_t *ucs;

#ifdef ROCKPAINT_TOUCH
    struct font *pf = rb->font_get( text_font );
#else
    struct font *pf = rb->font_get( FONT_UI );
#endif
    if( !pf ) pf = rb->font_get( FONT_SYSFIXED );

    ucs = rb->bidi_l2v( str, 1 );

    while( (ch = *ucs++) != 0 && x < buf_width )
    {
        int width;
        const unsigned char *bits;

        /* get proportional width and glyph bits */
        width = rb->font_get_width( pf, ch );

        if( ofs > width )
        {
            ofs -= width;
            continue;
        }

        bits = rb->font_get_bits( pf, ch );

        if (pf->depth)
            buffer_alpha_bitmap_part( buf, buf_width, buf_height, bits, ofs, 0,
                                      width, x, y, width - ofs, pf->height);
        else
            buffer_mono_bitmap_part( buf, buf_width, buf_height, bits, ofs, 0,
                                     width, x, y, width - ofs, pf->height);

        x += width - ofs;
        ofs = 0;
    }
}

#ifndef ROCKPAINT_TOUCH
/***********************************************************************
 * Menu handling
 ***********************************************************************/
enum {
        /* Main menu */
        MAIN_MENU_RESUME,
        MAIN_MENU_NEW, MAIN_MENU_LOAD, MAIN_MENU_SAVE,
        MAIN_MENU_SET_WIDTH, MAIN_MENU_SET_HEIGHT,
        MAIN_MENU_BRUSH_SIZE, MAIN_MENU_BRUSH_SPEED, MAIN_MENU_COLOR,
        MAIN_MENU_GRID_SIZE,
        MAIN_MENU_PLAYBACK_CONTROL,
        MAIN_MENU_EXIT,
     };
enum {
        /* Select action menu */
        SELECT_MENU_CUT, SELECT_MENU_COPY,
        SELECT_MENU_INVERT, SELECT_MENU_HFLIP, SELECT_MENU_VFLIP,
        SELECT_MENU_ROTATE90, SELECT_MENU_ROTATE180, SELECT_MENU_ROTATE270,
        SELECT_MENU_CANCEL,
     };
enum {
        /* Text menu */
        TEXT_MENU_TEXT, TEXT_MENU_FONT,
        TEXT_MENU_PREVIEW, TEXT_MENU_APPLY, TEXT_MENU_CANCEL,
     };

MENUITEM_STRINGLIST(main_menu, "Rockpaint", NULL,
                    "Resume", "New", "Load", "Save",
                    "Set Width", "Set Height",
                    "Brush Size", "Brush Speed",
                    "Choose Color", "Grid Size",
                    "Playback Control", "Exit");
MENUITEM_STRINGLIST(select_menu, "Select...", NULL,
                    "Cut", "Copy",
                    "Invert", "Horizontal Flip", "Vertical Flip",
                    "Rotate 90°", "Rotate 180°", "Rotate 270°",
                    "Cancel");
MENUITEM_STRINGLIST(text_menu, "Text", NULL,
                    "Set Text", "Change Font",
                    "Preview", "Apply", "Cancel");
static const int times_list[] = { 1, 2, 4, 8 };
static const int gridsize_list[] = { 0, 5, 10, 20 };
static const struct opt_items times_options[] = {
    { "1x", -1 }, { "2x", -1 }, { "4x", -1 }, { "8x", -1 }
};
static const struct opt_items gridsize_options[] = {
    { "No grid", -1 }, { "5px", -1 }, { "10px", -1 }, { "20px", -1 }
};

static int draw_window( int height, int width,
                         int *top, int *left,
                         const char *title )
{
    int fh;
    rb->lcd_getstringsize( title, NULL, &fh );
    fh++;

    const int _top = ( LCD_HEIGHT - height ) / 2;
    const int _left = ( LCD_WIDTH - width ) / 2;
    if( top ) *top = _top;
    if( left ) *left = _left;
    rb->lcd_set_background(COLOR_BLUE);
    rb->lcd_set_foreground(COLOR_LIGHTGRAY);
    rb->lcd_fillrect( _left, _top, width, height );
    rb->lcd_set_foreground(COLOR_BLUE);
    rb->lcd_fillrect( _left, _top, width, fh+4 );
    rb->lcd_set_foreground(COLOR_WHITE);
    rb->lcd_putsxy( _left+2, _top+2, title );
    rb->lcd_set_foreground(COLOR_BLACK);
    rb->lcd_drawrect( _left, _top, width, height );
    return _top+fh+4;
}
#endif /* ROCKPAINT_TOUCH */

/***********************************************************************
 * File browser
 ***********************************************************************/

char bbuf[MAX_PATH]; /* used by file and font browsers */
char bbuf_s[MAX_PATH]; /* used by file and font browsers */
struct tree_context *tree = NULL;

static bool check_extention(const char *filename, const char *ext)
{
    const char *p = rb->strrchr( filename, '.' );
    return ( p != NULL && !rb->strcasecmp( p, ext ) );
}

/* only displayes directories and .bmp files */
static bool callback_show_item(char *name, int attr, struct tree_context *tc)
{
    (void) tc;
    if( ( attr & ATTR_DIRECTORY ) ||
        ( !(attr & ATTR_DIRECTORY) && check_extention( name, ".bmp" ) ) )
    {
        return true;
    }
    return false;
}

static bool browse( char *dst, int dst_size, const char *start )
{
    struct browse_context browse = {
        .dirfilter = SHOW_ALL,
        .flags = BROWSE_SELECTONLY | BROWSE_NO_CONTEXT_MENU,
        .icon = Icon_NOICON,
        .root = start,
        .buf = dst,
        .bufsize = dst_size,
        .callback_show_item = callback_show_item,
    };

    rb->rockbox_browse(&browse);

    return (browse.flags & BROWSE_SELECTED);
}

/***********************************************************************
 * Font browser
 *
 * FIXME: This still needs some work ... it currently only works fine
 * on the simulators, disk spins too much on real targets -> rendered
 * font buffer needed.
 ***********************************************************************/
/*
 * cache font preview handling assumes:
 * - fvi doesn't decrease by more than 1.
 *   In other words, cache_first-1 must be cached before cache_first-2 is cached.
 * - there is enough space to store all preview currently displayed.
 */
#if 0 /* Broken crashy caching implementation that renders the font in the list  FS#13704 */
static bool browse_fonts( char *dst, int dst_size )
{
#define LINE_SPACE 2
#define PREVIEW_SIZE(x) ((x)->size)
#define PREVIEW_NEXT(x) (struct font_preview *)((char*)(x) + PREVIEW_SIZE(x))

    struct tree_context backup;
    struct entry *dc, *e;
    int dirfilter = SHOW_FONT;

    struct font_preview {
        unsigned short width;
        unsigned short height;
        size_t size;    /* to avoid calculating size each time. */
        fb_data preview[0];
    } *font_preview = NULL;

    int top = 0;

    int fvi = 0; /* first visible item */
    int lvi = 0; /* last visible item */
    int si = 0; /* selected item */
    int li = 0; /* last item */
    int nvih = 0; /* next visible item height */
    int i;
    bool need_redraw = true; /* Do we need to redraw ? */
    bool reset_font = false;
    bool ret = false;

    int cp = 0; /* current position */
    int sp = 0; /* selected position */
    int fh, fw; /* font height, width */

    unsigned char *cache = (unsigned char *) buffer + sizeof(buffer->text);
    size_t cache_size = sizeof(*buffer) - sizeof(buffer->text);
    size_t cache_used = 0;
    int cache_first = 0, cache_last = -1;
    char *a;

    rb->snprintf( bbuf_s, MAX_PATH, FONT_DIR "/%s.fnt",
                  rb->global_settings->font_file );

    tree = rb->tree_get_context();
    backup = *tree;
    dc = rb->tree_get_entries(tree);
    a = backup.currdir+rb->strlen(backup.currdir)-1;
    if( *a != '/' )
    {
        *++a = '/';
    }
    rb->strcpy( a+1, dc[tree->selected_item].name );
    tree->dirfilter = &dirfilter;
    tree->browse = NULL;
    rb->strcpy( bbuf, FONT_DIR "/" );
    rb->set_current_file( bbuf );

    if( buffer->text.initialized )
    {
        cache_used = buffer->text.cache_used;
        cache_first = buffer->text.cache_first;
        cache_last = buffer->text.cache_last;
        fvi = buffer->text.fvi;
        si = buffer->text.si;
    }
    buffer->text.initialized = true;

    while( 1 )
    {
        if( !need_redraw )
        {
            /* we don't need to redraw ... but we need to unselect
             * the previously selected item */
            rb->lcd_set_drawmode(DRMODE_COMPLEMENT);
            rb->lcd_fillrect( 10, sp, LCD_WIDTH-10, font_preview->height );
            rb->lcd_set_drawmode(DRMODE_SOLID);
        }

        if( need_redraw )
        {
            need_redraw = false;

            rb->lcd_set_foreground(COLOR_BLACK);
            rb->lcd_set_background(COLOR_LIGHTGRAY);
            rb->lcd_clear_display();

            rb->font_getstringsize( "Fonts", NULL, &fh, FONT_UI );
            rb->lcd_putsxy( 2, 2, "Fonts" );
            top = fh + 4 + LINE_SPACE;

            font_preview = (struct font_preview *) cache;
            /* get first font preview to be displayed. */
            for( i = cache_first; i < cache_last && i < fvi; i++ )
            {
                font_preview = PREVIEW_NEXT(font_preview);
            }
            for( ; fvi < lvi && nvih > 0; fvi++ )
            {
                nvih -= font_preview->height + LINE_SPACE;
                font_preview = PREVIEW_NEXT(font_preview);
            }
            nvih = 0;
            i = fvi;

            cp = top;
            while( cp <= LCD_HEIGHT+LINE_SPACE && i < tree->filesindir )
            {
                e = &dc[i];
                if( i < cache_first || i > cache_last )
                {
                    size_t siz;
                    reset_font = true;
                    rb->snprintf( bbuf, MAX_PATH, FONT_DIR "/%s", e->name );
                    rb->font_getstringsize( e->name, &fw, &fh, FONT_UI );
                    if( fw > LCD_WIDTH ) fw = LCD_WIDTH;
                    siz = (sizeof(struct font_preview) + fw*fh*FB_DATA_SZ+3) & ~3;
                    if( i < cache_first )
                    {
                        /* insert font preview to the top. */
                        cache_used = 0;
                        for( ; cache_first <= cache_last; cache_first++ )
                        {
                            font_preview = (struct font_preview *) (cache + cache_used);
                            size_t size = PREVIEW_SIZE(font_preview);
                            if( cache_used + size >= cache_size - siz )
                                break;
                            cache_used += size;
                        }
                        cache_last = cache_first-1;
                        cache_first = i;
                        rb->memmove( cache+siz, cache, cache_used );
                        font_preview = (struct font_preview *) cache;
                    }
                    else /* i > cache_last */
                    {
                        /* add font preview to the bottom. */
                        font_preview = (struct font_preview *) cache;
                        while( cache_used >= cache_size - siz )
                        {
                            cache_used -= PREVIEW_SIZE(font_preview);
                            font_preview = PREVIEW_NEXT(font_preview);
                            cache_first++;
                        }
                        cache_last = i;
                        rb->memmove( cache, font_preview, cache_used );
                        font_preview = (struct font_preview *) (cache + cache_used);
                    }
                    cache_used += siz;
                    /* create preview cache. */
                    font_preview->width = fw;
                    font_preview->height = fh;
                    font_preview->size = siz;
                    /* clear with background. */
                    for( siz = fw*fh; siz > 0; )
                    {
                        font_preview->preview[--siz] = COLOR_LIGHTGRAY;
                    }
                    buffer_putsxyofs( font_preview->preview,
                        fw, fh, 0, 0, 0, e->name );
                }
                else
                {
                    fw = font_preview->width;
                    fh = font_preview->height;
                }
                if( cp + fh >= LCD_HEIGHT )
                {
                    nvih = fh;
                    break;
                }
                rb->lcd_bitmap( font_preview->preview, 10, cp, fw, fh );
                cp += fh + LINE_SPACE;
                i++;
                font_preview = PREVIEW_NEXT(font_preview);
            }
            lvi = i-1;
            li = tree->filesindir-1;
            if( reset_font )
            {
             // fixme   rb->font_load(bbuf_s );
                reset_font = false;
            }
            if( lvi-fvi+1 < tree->filesindir )
            {
                rb->gui_scrollbar_draw( rb->screens[SCREEN_MAIN], 0, top,
                                       9, LCD_HEIGHT-top,
                                       tree->filesindir, fvi, lvi+1, VERTICAL );
            }
        }

        rb->lcd_set_drawmode(DRMODE_COMPLEMENT);
        sp = top;
        font_preview = (struct font_preview *) cache;
        for( i = cache_first; i < si; i++ )
        {
            if( i >= fvi )
                sp += font_preview->height + LINE_SPACE;
            font_preview = PREVIEW_NEXT(font_preview);
        }
        rb->lcd_fillrect( 10, sp, LCD_WIDTH-10, font_preview->height );
        rb->lcd_set_drawmode(DRMODE_SOLID);

        rb->lcd_update();

        switch( rb->button_get(true) )
        {
            case ROCKPAINT_UP:
            case ROCKPAINT_UP|BUTTON_REPEAT:
                if( si > 0 )
                {
                    si--;
                    if( si < fvi )
                    {
                        fvi = si;
                        nvih = 0;
                        need_redraw = true;
                    }
                }
                break;

            case ROCKPAINT_DOWN:
            case ROCKPAINT_DOWN|BUTTON_REPEAT:
                if( si < li )
                {
                    si++;
                    if( si > lvi )
                    {
                        need_redraw = true;
                    }
                }
                break;

            case ROCKPAINT_RIGHT:
#ifdef HAVE_PAD_BUTTONS
            case ROCKPAINT_PAD_DRAW:
#endif
            case ROCKPAINT_DRAW:
                ret = true;
                rb->snprintf( dst, dst_size, FONT_DIR "/%s", dc[si].name );
                /* fall through */
            case ROCKPAINT_LEFT:
#ifdef HAVE_PAD_BUTTONS
            case ROCKPAINT_PAD_QUIT:
            case ROCKPAINT_PAD_QUIT2:
#endif
            case ROCKPAINT_QUIT:
                buffer->text.cache_used = cache_used;
                buffer->text.cache_first = cache_first;
                buffer->text.cache_last = cache_last;
                buffer->text.fvi = fvi;
                buffer->text.si = si;
                *tree = backup;
                rb->set_current_file( backup.currdir );
                return ret;
        }
    }
#undef LINE_SPACE
#undef PREVIEW_SIZE
#undef PREVIEW_NEXT
}
#else /* simple uncached non-rendered fallback */
static bool browse_fonts( char *dst, int dst_size )
{
    /* taken from text_viewer */
    char font[MAX_PATH], name[MAX_FILENAME+10];
    rb->snprintf(name, sizeof(name), "%s.fnt", rb->global_settings->font_file);

    struct browse_context browse = {
        .dirfilter = SHOW_FONT,
        .flags = BROWSE_SELECTONLY | BROWSE_NO_CONTEXT_MENU,
        .title = rb->str(LANG_CUSTOM_FONT),
        .icon = Icon_Menu_setting,
        .root = FONT_DIR,
        .selected = name,
        .buf = font,
        .bufsize = sizeof(font),
        //.callback_show_item = &callback_show_font,
    };

    rb->rockbox_browse(&browse);

    if (browse.flags & BROWSE_SELECTED)
    {
        rb->snprintf( dst, dst_size, "%s", font );
        return true;
    }
    return false;
}
#endif

#ifndef ROCKPAINT_TOUCH
/***********************************************************************
 * HSVRGB Color chooser
 ***********************************************************************/
static unsigned int color_chooser( unsigned int color )
{
    int red = RGB_UNPACK_RED( color );
    int green = RGB_UNPACK_GREEN( color );
    int blue = RGB_UNPACK_BLUE( color );
    int hue, saturation, value;
    int r, g, b; /* temp variables */
    int i, top, left;
    int button;
    int *pval;
    static struct incdec_ctx ctxs[] = {
        { 3600, { 10, 100}, true },  /* hue */
        { 0xff, {  1,   8}, false }, /* the others */
    };

    enum BaseColor { Hue = 0, Saturation = 1, Value = 2,
                     Red = 3, Green = 4, Blue = 5 };
    enum BaseColor current = Red;
    bool has_changed;

    restore_screen();

    rgb2hsv( red, green, blue, &hue, &saturation, &value );

    while( 1 )
    {
        has_changed = false;
        color = LCD_RGBPACK( red, green, blue );

#define HEIGHT  ( 100 )
#define WIDTH   ( 150 )

        top = draw_window( HEIGHT, WIDTH, NULL, &left, "Color chooser" );
        top -= 15;

        for( i=0; i<100; i++ )
        {
            hsv2rgb( i*36, saturation, value, &r, &g, &b );
            rb->lcd_set_foreground( LCD_RGBPACK( r, g, b ) );
            rb->lcd_vline( left+15+i, top+20, top+27 );
            hsv2rgb( hue, i*255/100, value, &r, &g, &b );
            rb->lcd_set_foreground( LCD_RGBPACK( r, g, b ) );
            rb->lcd_vline( left+15+i, top+30, top+37 );
            hsv2rgb( hue, saturation, i*255/100, &r, &g, &b );
            rb->lcd_set_foreground( LCD_RGBPACK( r, g, b ) );
            rb->lcd_vline( left+15+i, top+40, top+47 );
            rb->lcd_set_foreground( LCD_RGBPACK( i*255/100, green, blue ) );
            rb->lcd_vline( left+15+i, top+50, top+57 );
            rb->lcd_set_foreground( LCD_RGBPACK( red, i*255/100, blue ) );
            rb->lcd_vline( left+15+i, top+60, top+67 );
            rb->lcd_set_foreground( LCD_RGBPACK( red, green, i*255/100 ) );
            rb->lcd_vline( left+15+i, top+70, top+77 );
        }

        rb->lcd_set_foreground(COLOR_BLACK);
#define POSITION( a, i ) \
        rb->lcd_drawpixel( left+14+i, top + 19 + a ); \
        rb->lcd_drawpixel( left+16+i, top + 19 + a ); \
        rb->lcd_drawpixel( left+14+i, top + 28 + a ); \
        rb->lcd_drawpixel( left+16+i, top + 28 + a );
        POSITION( 0, hue/36 );
        POSITION( 10, saturation*99/255 );
        POSITION( 20, value*99/255 );
        POSITION( 30, red*99/255 );
        POSITION( 40, green*99/255 );
        POSITION( 50, blue*99/255 );
#undef POSITION
        rb->lcd_set_background(COLOR_LIGHTGRAY);
        rb->lcd_setfont( FONT_SYSFIXED );
        rb->lcd_putsxyf( left + 117, top + 20, "%d", hue/10 );
        rb->lcd_putsxyf( left + 117, top + 30, "%d.%d",
                saturation/255, ((saturation*100)/255)%100 );
        rb->lcd_putsxyf( left + 117, top + 40, "%d.%d",
                value/255, ((value*100)/255)%100 );
        rb->lcd_putsxyf( left + 117, top + 50, "%d", red );
        rb->lcd_putsxyf( left + 117, top + 60, "%d", green );
        rb->lcd_putsxyf( left + 117, top + 70, "%d", blue );
        rb->lcd_setfont( FONT_UI );

#define CURSOR( l ) \
        rb->lcd_bitmap_transparent_part( rockpaint_hsvrgb, 1, 1, 16, left+l+1, top+20, 6, 58 ); \
        rb->lcd_bitmap_transparent_part( rockpaint_hsvrgb, 8, 10*current, 16, left+l, top+19+10*current, 8, 10 );
        CURSOR( 5 );
#undef CURSOR

        rb->lcd_set_foreground( color );
        rb->lcd_fillrect( left+15, top+85, 100, 8 );

        rb->lcd_update();

        switch( button = rb->button_get(true) )
        {
            case ROCKPAINT_UP:
                current = ( current + 5 )%6;
                break;

            case ROCKPAINT_DOWN:
                current = ( current + 1 )%6;
                break;

            case ROCKPAINT_LEFT:
            case ROCKPAINT_LEFT|BUTTON_REPEAT:
            case ROCKPAINT_RIGHT:
            case ROCKPAINT_RIGHT|BUTTON_REPEAT:
                has_changed = true;
                switch( current )
                {
                    case Hue:
                        pval = &hue;
                        break;
                    case Saturation:
                        pval = &saturation;
                        break;
                    case Value:
                        pval = &value;
                        break;
                    case Red:
                        pval = &red;
                        break;
                    case Green:
                        pval = &green;
                        break;
                    case Blue:
                        pval = &blue;
                        break;
                    default:
                        pval = NULL;
                        break;
                }
                if (pval)
                {
                    incdec_value(pval, &ctxs[(current != Hue? 1: 0)],
                        (button&ROCKPAINT_RIGHT), (button&BUTTON_REPEAT));
                }
                break;

#ifdef HAVE_PAD_BUTTONS
            case ROCKPAINT_PAD_DRAW:
#endif
            case ROCKPAINT_DRAW:
                return color;
        }
        if( has_changed )
        {
            switch( current )
            {
                case Hue:
                case Saturation:
                case Value:
                    hsv2rgb( hue, saturation, value, &red, &green, &blue );
                    break;

                case Red:
                case Green:
                case Blue:
                    rgb2hsv( red, green, blue, &hue, &saturation, &value );
                    break;
            }
        }
#undef HEIGHT
#undef WIDTH
    }
}
#endif /* ROCKPAINT_TOUCH */

/***********************************************************************
 * Misc routines
 ***********************************************************************/
static void init_buffer(void)
{
    int i;
    fb_data color = rp_colors[ bgdrawcolor ];
    for( i = 0; i < ROWS*COLS; i++ )
    {
        save_buffer[i] = color;
    }
}

#ifndef ROCKPAINT_TOUCH
static void draw_pixel(int x,int y)
{
    if( !preview )
    {
        if( x < 0 || x >= COLS || y < 0 || y >= ROWS ) return;
        if( isbg )
        {
            save_buffer[ x+y*COLS ] = rp_colors[bgdrawcolor];
        }
        else
        {
            save_buffer[ x+y*COLS ] = rp_colors[drawcolor];
        }
    }
    rb->lcd_drawpixel(x,y);
}

static void color_picker( int x, int y )
{
    if( preview )
    {
        rb->lcd_set_foreground( save_buffer[ x+y*COLS ] );
#define PSIZE 12
        rb->lcd_set_drawmode(DRMODE_COMPLEMENT);
        if( x >= COLS - PSIZE ) x -= PSIZE + 2;
        if( y >= ROWS - PSIZE ) y -= PSIZE + 2;
        rb->lcd_drawrect( x + 2, y + 2, PSIZE - 2, PSIZE - 2 );
        rb->lcd_set_drawmode(DRMODE_SOLID);
        rb->lcd_fillrect( x + 3, y + 3, PSIZE - 4, PSIZE - 4 );
#undef PSIZE
        rb->lcd_set_foreground( rp_colors[ drawcolor ] );
    }
    else
    {
        rp_colors[ drawcolor ] = save_buffer[ x+y*COLS ];
    }
}

static void draw_select_rectangle( int x1, int y1, int x2, int y2 )
/* This is a preview mode only function */
{
    int i,a;
    if( x1 > x2 )
    {
        i = x1;
        x1 = x2;
        x2 = i;
    }
    if( y1 > y2 )
    {
        i = y1;
        y1 = y2;
        y2 = i;
    }
    rb->lcd_set_drawmode(DRMODE_COMPLEMENT);
    i = 0;
    for( a = x1; a < x2; a++, i++ )
        if( i%2 )
            rb->lcd_drawpixel( a, y1 );
    for( a = y1; a < y2; a++, i++ )
        if( i%2 )
            rb->lcd_drawpixel( x2, a );
    if( y2 != y1 )
        for( a = x2; a > x1; a--, i++ )
            if( i%2 )
                rb->lcd_drawpixel( a, y2 );
    if( x2 != x1 )
        for( a = y2; a > y1; a--, i++ )
            if( i%2 )
                rb->lcd_drawpixel( x1, a );
    rb->lcd_set_drawmode(DRMODE_SOLID);
}
#endif /* ROCKPAINT_TOUCH */

static void copy_to_clipboard( void )
{
    /* This needs to be optimised ... but i'm lazy ATM */
    rb->memcpy( buffer->clipboard, save_buffer, COLS*ROWS*sizeof( fb_data ) );
}

/* no preview mode handling atm ... do we need it ? (one if) */
static void draw_invert( int x1, int y1, int x2, int y2 )
{
    int i;
    if( x1 > x2 )
    {
        i = x1;
        x1 = x2;
        x2 = i;
    }
    if( y1 > y2 )
    {
        i = y1;
        y1 = y2;
        y2 = i;
    }

    rb->lcd_set_drawmode(DRMODE_COMPLEMENT);
    rb->lcd_fillrect( x1, y1, x2-x1+1, y2-y1+1 );
    rb->lcd_set_drawmode(DRMODE_SOLID);

    for( ; y1<=y2; y1++ )
    {
        for( i = x1; i<=x2; i++ )
        {
            save_buffer[ y1*COLS + i ] = ~save_buffer[ y1*COLS + i ];
        }
    }
    /*if( update )*/ rb->lcd_update();
}

static void draw_hflip( int x1, int y1, int x2, int y2 )
{
    int i;
    if( x1 > x2 )
    {
        i = x1;
        x1 = x2;
        x2 = i;
    }
    if( y1 > y2 )
    {
        i = y1;
        y1 = y2;
        y2 = i;
    }

    copy_to_clipboard();

    for( i = 0; i <= y2 - y1; i++ )
    {
        rb->memcpy( save_buffer+(y1+i)*COLS+x1,
                    buffer->clipboard+(y2-i)*COLS+x1,
                    (x2-x1+1)*sizeof( fb_data ) );
    }
    restore_screen();
    rb->lcd_update();
}

static void draw_vflip( int x1, int y1, int x2, int y2 )
{
    int i;
    if( x1 > x2 )
    {
        i = x1;
        x1 = x2;
        x2 = i;
    }
    if( y1 > y2 )
    {
        i = y1;
        y1 = y2;
        y2 = i;
    }

    copy_to_clipboard();

    for( ; y1 <= y2; y1++ )
    {
        for( i = 0; i <= x2 - x1; i++ )
        {
            save_buffer[y1*COLS+x1+i] = buffer->clipboard[y1*COLS+x2-i];
        }
    }
    restore_screen();
    rb->lcd_update();
}

/* direction: -1 = left, 1 = right */
static void draw_rot_90_deg( int x1, int y1, int x2, int y2, int direction )
{
    int i, j;
    if( x1 > x2 )
    {
        i = x1;
        x1 = x2;
        x2 = i;
    }
    if( y1 > y2 )
    {
        i = y1;
        y1 = y2;
        y2 = i;
    }

    copy_to_clipboard();

    fb_data color = rp_colors[ bgdrawcolor ];
    const int width = x2 - x1, height = y2 - y1;
    const int sub_half = width/2-height/2, add_half = (width+height)/2;
    if( width > height )
    {
        for( i = 0; i <= height; i++ )
        {
            for( j = 0; j < sub_half; j++ )
                save_buffer[(y1+i)*COLS+x1+j] = color;
            for( j = add_half+1; j <= width; j++ )
                save_buffer[(y1+i)*COLS+x1+j] = color;
        }
    }
    else if( width < height )
    {
        for( j = 0; j <= width; j++ )
        {
            for( i = 0; i < -sub_half; i++ )
                save_buffer[(y1+i)*COLS+x1+j] = color;
            for( i = add_half+1; i <= height; i++ )
                save_buffer[(y1+i)*COLS+x1+j] = color;
        }
    }
    int x3 = x1 + sub_half, y3 = y1 - sub_half;
    int is = x3<0?-x3:0, ie = COLS-x3-1, js = y3<0?-y3:0, je = ROWS-y3-1;
    if( ie > height ) ie = height;
    if( je > width ) je = width;
    for( i = is; i <= ie; i++ )
    {
        for( j = js; j <= je; j++ )
        {
            int x, y;
            if(direction > 0)
            {
                x = x1+j;
                y = y1+height-i;
            }
            else
            {
                x = x1+width-j;
                y = y1+i;
            }
            save_buffer[(y3+j)*COLS+x3+i] = buffer->clipboard[y*COLS+x];
        }
    }
    restore_screen();
    rb->lcd_update();
}

#ifndef ROCKPAINT_TOUCH
static void draw_paste_rectangle( int src_x1, int src_y1, int src_x2,
                                  int src_y2, int x1, int y1, int cut )
{
    int i, width, height;
    if( cut )
    {
        i = drawcolor;
        drawcolor = bgdrawcolor;
        draw_rect_full( src_x1, src_y1, src_x2, src_y2 );
        drawcolor = i;
    }
    if( src_x1 > src_x2 )
    {
        i = src_x1;
        src_x1 = src_x2;
        src_x2 = i;
    }
    if( src_y1 > src_y2 )
    {
        i = src_y1;
        src_y1 = src_y2;
        src_y2 = i;
    }
    width = src_x2 - src_x1 + 1;
    height = src_y2 - src_y1 + 1;
    /* clipping */
    if( x1 + width > COLS )
        width = COLS - x1;
    if( y1 + height > ROWS )
        height = ROWS - y1;

    rb->lcd_bitmap_part( buffer->clipboard, src_x1, src_y1, COLS,
                         x1, y1, width, height );
    if( !preview )
    {
        for( i = 0; i < height; i++ )
        {
            rb->memcpy( save_buffer+(y1+i)*COLS+x1,
                        buffer->clipboard+(src_y1+i)*COLS+src_x1,
                        width*sizeof( fb_data ) );
        }
    }
}

static void show_grid( bool update )
{
    int i;
    if( gridsize > 0 )
    {
        rb->lcd_set_drawmode(DRMODE_COMPLEMENT);
        for( i = gridsize; i < img_width; i+= gridsize )
        {
            rb->lcd_vline( i, 0, img_height-1 );
        }
        for( i = gridsize; i < img_height; i+= gridsize )
        {
            rb->lcd_hline( 0, img_width-1, i );
        }
        rb->lcd_set_drawmode(DRMODE_SOLID);
        if( update ) rb->lcd_update();
    }
}

static void draw_text( int x, int y )
{
    int selected = 0;
    int current_font_id = rb->global_status->font_id[SCREEN_MAIN];
    buffer->text.text[0] = '\0';
    buffer->text.font[0] = '\0';
    while( 1 )
    {
        switch( rb->do_menu( &text_menu, &selected, NULL, NULL ) )
        {
            case TEXT_MENU_TEXT:
                rb->lcd_set_foreground(COLOR_BLACK);
                rb->kbd_input( buffer->text.text, MAX_TEXT, NULL );
                break;

            case TEXT_MENU_FONT:
                if (current_font_id != rb->global_status->font_id[SCREEN_MAIN])
                    rb->font_unload(current_font_id);
                if(browse_fonts( buffer->text.font, MAX_PATH ) )
                {
                    current_font_id = rb->font_load(buffer->text.font );
                    rb->lcd_setfont(current_font_id);
                }
                break;

            case TEXT_MENU_PREVIEW:
                rb->lcd_set_foreground( rp_colors[ drawcolor ] );
                while( 1 )
                {
                    int button;
                    restore_screen();
                    rb->lcd_putsxy( x, y, buffer->text.text );
                    rb->lcd_update();
                    switch( button = rb->button_get( true ) )
                    {
                        case ROCKPAINT_LEFT:
                        case ROCKPAINT_LEFT | BUTTON_REPEAT:
                        case ROCKPAINT_RIGHT:
                        case ROCKPAINT_RIGHT | BUTTON_REPEAT:
                            incdec_value(&x, &incdec_x,
                                (button&ROCKPAINT_RIGHT), (button&BUTTON_REPEAT));
                            break;

                        case ROCKPAINT_UP:
                        case ROCKPAINT_UP | BUTTON_REPEAT:
                        case ROCKPAINT_DOWN:
                        case ROCKPAINT_DOWN | BUTTON_REPEAT:
                            incdec_value(&y, &incdec_y,
                                (button&ROCKPAINT_DOWN), (button&BUTTON_REPEAT));
                            break;

#ifdef HAVE_PAD_BUTTONS
                        case ROCKPAINT_PAD_DRAW:
#endif
                        case ROCKPAINT_DRAW:
                            break;
                        default:
                            if(rb->default_event_handler(button)
                                == SYS_USB_CONNECTED)
                                button = ROCKPAINT_DRAW;
                            break;
                    }
#ifdef HAVE_PAD_BUTTONS
                    if( button == ROCKPAINT_DRAW
                        || button == ROCKPAINT_PAD_DRAW ) break;
#else
                    if( button == ROCKPAINT_DRAW ) break;
#endif
                }
                break;

            case TEXT_MENU_APPLY:
                rb->lcd_set_foreground( rp_colors[ drawcolor ] );
                buffer_putsxyofs( save_buffer, COLS, ROWS, x, y, 0,
                                  buffer->text.text );
                /* fallthrough */
            case TEXT_MENU_CANCEL:
            default:
                restore_screen();
                if( buffer->text.font[0] )
                {
                    rb->snprintf( buffer->text.font, MAX_PATH,
                                  FONT_DIR "/%s.fnt",
                                  rb->global_settings->font_file );
                    if (current_font_id != rb->global_status->font_id[SCREEN_MAIN])
                        rb->font_unload(current_font_id);
                    rb->lcd_setfont(FONT_UI);
                }
                return;
        }
    }
}

static void draw_brush( int x, int y )
{
    int i,j;
    for( i=-bsize/2+(bsize+1)%2; i<=bsize/2; i++ )
    {
        for( j=-bsize/2+(bsize+1)%2; j<=bsize/2; j++ )
        {
            draw_pixel( x+i, y+j );
        }
    }
}
#endif /* ROCKPAINT_TOUCH */

/* This is an implementation of Bresenham's line algorithm.
 * See http://en.wikipedia.org/wiki/Bresenham%27s_line_algorithm.
 */
static void draw_line( int x1, int y1, int x2, int y2 )
{
    int x = x1;
    int y = y1;
    int deltax = x2 - x1;
    int deltay = y2 - y1;
    int i;

    int xerr = abs(deltax);
    int yerr = abs(deltay);
    int xstep = deltax > 0 ? 1 : -1;
    int ystep = deltay > 0 ? 1 : -1;
    int err;

    if (yerr > xerr)
    {
        /* more vertical */
        err = yerr;
        xerr <<= 1;
        yerr <<= 1;

        /* to leave off the last pixel of the line, leave off the "+ 1" */
        for (i = err + 1; i; --i)
        {
            draw_pixel(x, y);
            y += ystep;
            err -= xerr;
            if (err < 0) {
                x += xstep;
                err += yerr;
            }
        }
    }
    else
    {
        /* more horizontal */
        err = xerr;
        xerr <<= 1;
        yerr <<= 1;

        for (i = err + 1; i; --i)
        {
            draw_pixel(x, y);
            x += xstep;
            err -= yerr;
            if (err < 0) {
                y += ystep;
                err += xerr;
            }
        }
    }
}

#ifndef ROCKPAINT_TOUCH
static void draw_curve( int x1, int y1, int x2, int y2,
                       int xa, int ya, int xb, int yb )
{
    int i = 0;
    short xl1, yl1;
    short xl2, yl2;
    short xl3, yl3;
    short xl4, yl4;
    short xr1, yr1;
    short xr2, yr2;
    short xr3, yr3;
    short xr4, yr4;
    short depth;
    short xh, yh;

    if( x1 == x2 && y1 == y2 )
    {
        draw_pixel( x1, y1 );
        return;
    }

//    if( preview )
    {
        rb->lcd_set_drawmode(DRMODE_COMPLEMENT);
        if( xa == -1 || ya == -1 )
        {
            rb->lcd_drawline( x1, y1, xb, yb );
            rb->lcd_drawline( x2, y2, xb, yb );
        }
        else
        {
            rb->lcd_drawline( x1, y1, xa, ya );
            rb->lcd_drawline( x2, y2, xb, yb );
        }
        rb->lcd_set_drawmode(DRMODE_SOLID);
    }

    if( xa == -1 || ya == -1 )
    /* We only have 3 of the points
     * This will currently only be used in preview mode */
    {
#define PUSH( a1, b1, a2, b2, a3, b3, d ) \
        buffer->bezier[i].x1 = a1; \
        buffer->bezier[i].y1 = b1; \
        buffer->bezier[i].x2 = a2; \
        buffer->bezier[i].y2 = b2; \
        buffer->bezier[i].x3 = a3; \
        buffer->bezier[i].y3 = b3; \
        buffer->bezier[i].depth = d; \
        i++;
#define POP( a1, b1, a2, b2, a3, b3, d ) \
        i--; \
        a1 = buffer->bezier[i].x1; \
        b1 = buffer->bezier[i].y1; \
        a2 = buffer->bezier[i].x2; \
        b2 = buffer->bezier[i].y2; \
        a3 = buffer->bezier[i].x3; \
        b3 = buffer->bezier[i].y3; \
        d = buffer->bezier[i].depth;

        PUSH( x1<<4, y1<<4, xb<<4, yb<<4, x2<<4, y2<<4, 0 );
        while( i )
        {
            /* de Casteljau's algorithm (see wikipedia) */
            POP( xl1, yl1, xb, yb, xr3, yr3, depth );
            if( depth < 10 ) /* check that the stack's 'i' doesn't overflow */
            {
                xl2 = ( xl1 + xb )>>1;
                yl2 = ( yl1 + yb )>>1;
                xr2 = ( xb + xr3 )>>1;
                yr2 = ( yb + yr3 )>>1;
                xr1 = ( xl2 + xr2 )>>1;
                yr1 = ( yl2 + yr2 )>>1;
                xl3 = xr1;
                yl3 = yr1;
                PUSH( xl1, yl1, xl2, yl2, xl3, yl3, depth+1 );
                PUSH( xr1, yr1, xr2, yr2, xr3, yr3, depth+1 );
            }
            else
            {
                draw_line( ((xl1>>3)+1)>>1, ((yl1>>3)+1)>>1,
                          ((xr3>>3)+1)>>1, ((yr3>>3)+1)>>1 );
            }
        }
#undef PUSH
#undef POP
    }
    else /* We have the 4 points */
    {
#define PUSH( a1, b1, a2, b2, a3, b3, a4, b4, d ) \
        buffer->bezier[i].x1 = a1; \
        buffer->bezier[i].y1 = b1; \
        buffer->bezier[i].x2 = a2; \
        buffer->bezier[i].y2 = b2; \
        buffer->bezier[i].x3 = a3; \
        buffer->bezier[i].y3 = b3; \
        buffer->bezier[i].x4 = a4; \
        buffer->bezier[i].y4 = b4; \
        buffer->bezier[i].depth = d; \
        i++;
#define POP( a1, b1, a2, b2, a3, b3, a4, b4, d ) \
        i--; \
        a1 = buffer->bezier[i].x1; \
        b1 = buffer->bezier[i].y1; \
        a2 = buffer->bezier[i].x2; \
        b2 = buffer->bezier[i].y2; \
        a3 = buffer->bezier[i].x3; \
        b3 = buffer->bezier[i].y3; \
        a4 = buffer->bezier[i].x4; \
        b4 = buffer->bezier[i].y4; \
        d = buffer->bezier[i].depth;

        PUSH( x1<<4, y1<<4, xa<<4, ya<<4, xb<<4, yb<<4, x2<<4, y2<<4, 0 );
        while( i )
        {
            /* de Casteljau's algorithm (see wikipedia) */
            POP( xl1, yl1, xa, ya, xb, yb, xr4, yr4, depth );
            if( depth < 10 ) /* check that the stack's 'i' doesn't overflow */
            {
                xl2 = ( xl1 + xa )>>1;
                yl2 = ( yl1 + ya )>>1;
                xh = ( xa + xb )>>1;
                yh = ( ya + yb )>>1;
                xr3 = ( xb + xr4 )>>1;
                yr3 = ( yb + yr4 )>>1;
                xl3 = ( xl2 + xh )>>1;
                yl3 = ( yl2 + yh )>>1;
                xr2 = ( xr3 + xh )>>1;
                yr2 = ( yr3 + yh )>>1;
                xl4 = ( xl3 + xr2 )>>1;
                yl4 = ( yl3 + yr2 )>>1;
                xr1 = xl4;
                yr1 = yl4;
                PUSH( xl1, yl1, xl2, yl2, xl3, yl3, xl4, yl4, depth+1 );
                PUSH( xr1, yr1, xr2, yr2, xr3, yr3, xr4, yr4, depth+1 );
            }
            else
            {
                draw_line( ((xl1>>3)+1)>>1, ((yl1>>3)+1)>>1,
                          ((xr4>>3)+1)>>1, ((yr4>>3)+1)>>1 );
            }
        }
#undef PUSH
#undef POP
    }
}
#endif /* ROCKPAINT_TOUCH */

static void draw_rect( int x1, int y1, int x2, int y2 )
{
    draw_line( x1, y1, x1, y2 );
    draw_line( x1, y1, x2, y1 );
    draw_line( x1, y2, x2, y2 );
    draw_line( x2, y1, x2, y2 );
}

#ifndef ROCKPAINT_TOUCH
static void togglebg( void )
{
    if( isbg )
    {
        rb->lcd_set_foreground( rp_colors[ drawcolor ] );
    }
    else
    {
        rb->lcd_set_foreground( rp_colors[ bgdrawcolor ] );
    }
    isbg = !isbg;
}

static void draw_rect_full( int x1, int y1, int x2, int y2 )
{
    /* GRUIK */
    int x;
    togglebg();
    if( x1 > x2 )
    {
        x = x1;
        x1 = x2;
        x2 = x;
    }
    x = x1;
    do {
        draw_line( x, y1, x, y2 );
    } while( ++x <= x2 );
    togglebg();
    draw_rect( x1, y1, x2, y2 );
}
#endif /* ROCKPAINT_TOUCH */

static void draw_oval( int x1, int y1, int x2, int y2, bool full )
{
    /* TODO: simplify :) */
    int cx = (x1+x2)>>1;
    int cy = (y1+y2)>>1;

    int rx = (x1-x2)>>1;
    int ry = (y1-y2)>>1;
    if( rx < 0 ) rx *= -1;
    if( ry < 0 ) ry *= -1;

    if( rx == 0 || ry == 0 )
    {
        draw_line( x1, y1, x2, y2 );
        return;
    }

    int x,y;
    int dst, old_dst;

    for( x = 0; x < rx; x++ )
    {
        y = 0;
        dst = -0xfff;
        do {
            old_dst = dst;
            dst = ry * ry * x * x + rx * rx * y * y - rx * rx * ry * ry;
            y++;
        } while( dst < 0 );
        if( -old_dst < dst ) y--;
        if( full )
        {
            draw_line( cx+x, cy, cx+x, cy+y );
            draw_line( cx+x, cy, cx+x, cy-y );
            draw_line( cx-x, cy, cx-x, cy+y );
            draw_line( cx-x, cy, cx-x, cy-y );
        }
        else
        {
            draw_pixel( cx+x, cy+y );
            draw_pixel( cx+x, cy-y );
            draw_pixel( cx-x, cy+y );
            draw_pixel( cx-x, cy-y );
        }
    }
    for( y = 0; y < ry; y++ )
    {
        x = 0;
        dst = -0xfff;
        do {
            old_dst = dst;
            dst = ry * ry * x * x + rx * rx * y * y - rx * rx * ry * ry;
            x++;
        } while( dst < 0 );
        if( -old_dst < dst ) x--;
        if( full )
        {
            draw_line( cx+x, cy, cx+x, cy+y );
            draw_line( cx+x, cy, cx+x, cy-y );
            draw_line( cx-x, cy, cx-x, cy+y );
            draw_line( cx-x, cy, cx-x, cy-y );
        }
        else
        {
            draw_pixel( cx+x, cy+y );
            draw_pixel( cx+x, cy-y );
            draw_pixel( cx-x, cy+y );
            draw_pixel( cx-x, cy-y );
        }
    }
}

#ifndef ROCKPAINT_TOUCH
static void draw_oval_empty( int x1, int y1, int x2, int y2 )
{
    draw_oval( x1, y1, x2, y2, false );
}

static void draw_oval_full( int x1, int y1, int x2, int y2 )
{
    togglebg();
    draw_oval( x1, y1, x2, y2, true );
    togglebg();
    draw_oval( x1, y1, x2, y2, false );
}

static void draw_fill( int x0, int y0 )
{
#define PUSH( a, b ) \
    draw_pixel( (int)a, (int)b ); \
    buffer->coord[i].x = a; \
    buffer->coord[i].y = b; \
    i++;
#define POP( a, b ) \
    i--; \
    a = buffer->coord[i].x; \
    b = buffer->coord[i].y;

    unsigned int i=0;
    short x = x0;
    short y = y0;
    unsigned int prev_color = save_buffer[ x0+y0*COLS ];

    if( preview )
        return;
    if( prev_color == rp_colors[ drawcolor ] ) return;

    PUSH( x, y );

    while( i != 0 )
    {
        POP( x, y );
        if( x > 0 && save_buffer[x-1+y*COLS] == prev_color )
        {
            PUSH( x-1, y );
        }
        if( x < COLS-1 && save_buffer[x+1+y*COLS] == prev_color )
        {
            PUSH( x+1, y );
        }
        if( y > 0 && save_buffer[x+(y-1)*COLS] == prev_color )
        {
            PUSH( x, y-1 );
        }
        if( y < ROWS - 1 && save_buffer[x+(y+1)*COLS] == prev_color )
        {
            PUSH( x, y+1 );
        }
    }
#undef PUSH
#undef POP

}

/* For preview purposes only */
/* use same algorithm as draw_line() to draw line. */
static void line_gradient( int x1, int y1, int x2, int y2 )
{
    int h1, s1, v1, h2, s2, v2, r, g, b;
    int xerr = x2 - x1, yerr = y2 - y1, xstep, ystep;
    int i, delta, err;
    fb_data color1, color2;

    if( xerr == 0 && yerr == 0 )
    {
        draw_pixel( x1, y1 );
        return;
    }

    xstep = xerr > 0 ? 1 : -1;
    ystep = yerr > 0 ? 1 : -1;
    xerr = abs(xerr) << 1;
    yerr = abs(yerr) << 1;

    color1 = rp_colors[ bgdrawcolor ];
    color2 = rp_colors[ drawcolor ];

    r = RGB_UNPACK_RED( color1 );
    g = RGB_UNPACK_GREEN( color1 );
    b = RGB_UNPACK_BLUE( color1 );
    rgb2hsv( r, g, b, &h1, &s1, &v1 );

    r = RGB_UNPACK_RED( color2 );
    g = RGB_UNPACK_GREEN( color2 );
    b = RGB_UNPACK_BLUE( color2 );
    rgb2hsv( r, g, b, &h2, &s2, &v2 );

    if( xerr > yerr )
    {
        err = xerr>>1;
        delta = err+1;
        /* to leave off the last pixel of the line, leave off the "+ 1" */
        for (i = delta; i; --i)
        {
            hsv2rgb( h2+((h1-h2)*i)/delta,
                     s2+((s1-s2)*i)/delta,
                     v2+((v1-v2)*i)/delta,
                     &r, &g, &b );
            rp_colors[ drawcolor ] = LCD_RGBPACK( r, g, b );
            rb->lcd_set_foreground( rp_colors[ drawcolor ] );
            draw_pixel(x1, y1);
            x1 += xstep;
            err -= yerr;
            if (err < 0) {
                y1 += ystep;
                err += xerr;
            }
        }
    }
    else /* yerr >= xerr */
    {
        err = yerr>>1;
        delta = err+1;
        for (i = delta; i; --i)
        {
            hsv2rgb( h2+((h1-h2)*i)/delta,
                     s2+((s1-s2)*i)/delta,
                     v2+((v1-v2)*i)/delta,
                     &r, &g, &b );
            rp_colors[ drawcolor ] = LCD_RGBPACK( r, g, b );
            rb->lcd_set_foreground( rp_colors[ drawcolor ] );
            draw_pixel(x1, y1);
            y1 += ystep;
            err -= xerr;
            if (err < 0) {
                x1 += xstep;
                err += yerr;
            }
        }
    }
    rp_colors[ drawcolor ] = color2;
}

/* macros used by linear_gradient() and radial_gradient(). */
#define PUSH( _x, _y ) \
    save_buffer[(_x)+(_y)*COLS] = mark_color; \
    buffer->coord[i].x = (short)(_x); \
    buffer->coord[i].y = (short)(_y); \
    i++;
#define POP( _x, _y ) \
    i--; \
    _x = (int)buffer->coord[i].x; \
    _y = (int)buffer->coord[i].y;
#define PUSH2( _x, _y ) \
    j--; \
    buffer->coord[j].x = (short)(_x); \
    buffer->coord[j].y = (short)(_y);
#define POP2( _x, _y ) \
    _x = (int)buffer->coord[j].x; \
    _y = (int)buffer->coord[j].y; \
    j++;

static void linear_gradient( int x1, int y1, int x2, int y2 )
{
    int r1 = RGB_UNPACK_RED( rp_colors[ bgdrawcolor ] );
    int g1 = RGB_UNPACK_GREEN( rp_colors[ bgdrawcolor ] );
    int b1 = RGB_UNPACK_BLUE( rp_colors[ bgdrawcolor ] );
    int r2 = RGB_UNPACK_RED( rp_colors[ drawcolor ] );
    int g2 = RGB_UNPACK_GREEN( rp_colors[ drawcolor ] );
    int b2 = RGB_UNPACK_BLUE( rp_colors[ drawcolor ] );
    fb_data color = rp_colors[ drawcolor ];

    int h1, s1, v1, h2, s2, v2, r, g, b;

    /* radius^2 */
    int radius2 = ( x1 - x2 ) * ( x1 - x2 ) + ( y1 - y2 ) * ( y1 - y2 );
    int dist2, i=0, j=COLS*ROWS;

    /* We only propagate the gradient to neighboring pixels with the same
     * color as ( x1, y1 ) */
    fb_data prev_color = save_buffer[ x1+y1*COLS ];
    /* to mark pixel that the pixel is already in LIFO. */
    fb_data mark_color = ~prev_color;

    int x = x1;
    int y = y1;

    if( radius2 == 0 ) return;
    if( preview )
    {
        line_gradient( x1, y1, x2, y2 );
        return;
    }
    if( rp_colors[ drawcolor ] == rp_colors[ bgdrawcolor ] )
    {
        draw_fill( x1, y1 );
        return;
    }

    rgb2hsv( r1, g1, b1, &h1, &s1, &v1 );
    rgb2hsv( r2, g2, b2, &h2, &s2, &v2 );

    PUSH( x, y );

    while( i > 0 )
    {
        POP( x, y );

        dist2 = ( x2 - x1 ) * ( x - x1 ) + ( y2 - y1 ) * ( y - y1 );
        if( dist2 <= 0 )
        {
            rp_colors[ drawcolor ] = rp_colors[ bgdrawcolor ];
        }
        else if( dist2 < radius2 )
        {
            hsv2rgb( h1+((h2-h1)*dist2)/radius2,
                     s1+((s2-s1)*dist2)/radius2,
                     v1+((v2-v1)*dist2)/radius2,
                     &r, &g, &b );
            rp_colors[ drawcolor ] = LCD_RGBPACK( r, g, b );
        }
        else
        {
            rp_colors[ drawcolor ] = color;
        }
        if( rp_colors[ drawcolor ] == prev_color )
        {
            /* "mark" that pixel was checked. correct color later. */
            PUSH2( x, y );
            rp_colors[ drawcolor ] = mark_color;
        }
        rb->lcd_set_foreground( rp_colors[ drawcolor ] );
        draw_pixel( x, y );

        if( x > 0 && save_buffer[x-1+y*COLS] == prev_color )
        {
            PUSH( x-1, y );
        }
        if( x < COLS-1 && save_buffer[x+1+y*COLS] == prev_color )
        {
            PUSH( x+1, y );
        }
        if( y > 0 && save_buffer[x+(y-1)*COLS] == prev_color )
        {
            PUSH( x, y-1 );
        }
        if( y < ROWS - 1 && save_buffer[x+(y+1)*COLS] == prev_color )
        {
            PUSH( x, y+1 );
        }
    }
    while (j < COLS*ROWS)
    {
        /* correct color. */
        POP2( x, y );
        rp_colors[ drawcolor ] = prev_color;
        rb->lcd_set_foreground( rp_colors[ drawcolor ] );
        draw_pixel( x, y );
    }
    rp_colors[ drawcolor ] = color;
}

static void radial_gradient( int x1, int y1, int x2, int y2 )
{
    int r1 = RGB_UNPACK_RED( rp_colors[ bgdrawcolor ] );
    int g1 = RGB_UNPACK_GREEN( rp_colors[ bgdrawcolor ] );
    int b1 = RGB_UNPACK_BLUE( rp_colors[ bgdrawcolor ] );
    int r2 = RGB_UNPACK_RED( rp_colors[ drawcolor ] );
    int g2 = RGB_UNPACK_GREEN( rp_colors[ drawcolor ] );
    int b2 = RGB_UNPACK_BLUE( rp_colors[ drawcolor ] );
    fb_data color = rp_colors[ drawcolor ];

    int h1, s1, v1, h2, s2, v2, r, g, b;

    /* radius^2 */
    int radius2 = ( x1 - x2 ) * ( x1 - x2 ) + ( y1 - y2 ) * ( y1 - y2 );
    int dist2, i=0, j=COLS*ROWS;

    /* We only propagate the gradient to neighboring pixels with the same
     * color as ( x1, y1 ) */
    fb_data prev_color = save_buffer[ x1+y1*COLS ];
    /* to mark pixel that the pixel is already in LIFO. */
    fb_data mark_color = ~prev_color;

    int x = x1;
    int y = y1;

    if( radius2 == 0 ) return;
    if( preview )
    {
        line_gradient( x1, y1, x2, y2 );
        return;
    }
    if( rp_colors[ drawcolor ] == rp_colors[ bgdrawcolor ] )
    {
        draw_fill( x1, y1 );
        return;
    }

    rgb2hsv( r1, g1, b1, &h1, &s1, &v1 );
    rgb2hsv( r2, g2, b2, &h2, &s2, &v2 );

    PUSH( x, y );

    while( i > 0 )
    {
        POP( x, y );

        dist2 = ( x - x1 ) * ( x - x1 ) + ( y - y1 ) * ( y - y1 );
        if( dist2 < radius2 )
        {
            hsv2rgb( h1+((h2-h1)*dist2)/radius2,
                     s1+((s2-s1)*dist2)/radius2,
                     v1+((v2-v1)*dist2)/radius2,
                     &r, &g, &b );
            rp_colors[ drawcolor ] = LCD_RGBPACK( r, g, b );
        }
        else
        {
            rp_colors[ drawcolor ] = color;
        }
        if( rp_colors[ drawcolor ] == prev_color )
        {
            /* "mark" that pixel was checked. correct color later. */
            PUSH2( x, y );
            rp_colors[ drawcolor ] = mark_color;
        }
        rb->lcd_set_foreground( rp_colors[ drawcolor ] );
        draw_pixel( x, y );

        if( x > 0 && save_buffer[x-1+y*COLS] == prev_color )
        {
            PUSH( x-1, y );
        }
        if( x < COLS-1 && save_buffer[x+1+y*COLS] == prev_color )
        {
            PUSH( x+1, y );
        }
        if( y > 0 && save_buffer[x+(y-1)*COLS] == prev_color )
        {
            PUSH( x, y-1 );
        }
        if( y < ROWS - 1 && save_buffer[x+(y+1)*COLS] == prev_color )
        {
            PUSH( x, y+1 );
        }
    }
    while (j < COLS*ROWS)
    {
        /* correct color. */
        POP2( x, y );
        rp_colors[ drawcolor ] = prev_color;
        rb->lcd_set_foreground( rp_colors[ drawcolor ] );
        draw_pixel( x, y );
    }
    rp_colors[ drawcolor ] = color;
}

#undef PUSH
#undef POP
#undef PUSH2
#undef POP2

static void draw_toolbars(bool update)
{
    int i;
#define TOP (LCD_HEIGHT-TB_HEIGHT)
    rb->lcd_set_background( COLOR_LIGHTGRAY );
    rb->lcd_set_foreground( COLOR_LIGHTGRAY );
    rb->lcd_fillrect( 0, TOP, LCD_WIDTH, TB_HEIGHT );
    rb->lcd_set_foreground( COLOR_BLACK );
    rb->lcd_drawrect( 0, TOP, LCD_WIDTH, TB_HEIGHT );

    rb->lcd_set_foreground( rp_colors[ bgdrawcolor ] );
    rb->lcd_fillrect( TB_SC_BG_LEFT, TOP+TB_SC_BG_TOP,
                      TB_SC_SIZE, TB_SC_SIZE );
    rb->lcd_set_foreground(ROCKPAINT_PALETTE);
    rb->lcd_drawrect( TB_SC_BG_LEFT, TOP+TB_SC_BG_TOP,
                      TB_SC_SIZE, TB_SC_SIZE );
    rb->lcd_set_foreground( rp_colors[ drawcolor ] );
    rb->lcd_fillrect( TB_SC_FG_LEFT, TOP+TB_SC_FG_TOP,
                      TB_SC_SIZE, TB_SC_SIZE );
    rb->lcd_set_foreground(ROCKPAINT_PALETTE);
    rb->lcd_drawrect( TB_SC_FG_LEFT, TOP+TB_SC_FG_TOP,
                      TB_SC_SIZE, TB_SC_SIZE );

    for( i=0; i<18; i++ )
    {
        rb->lcd_set_foreground( rp_colors[i] );
        rb->lcd_fillrect(
                TB_PL_LEFT+(i%9)*( TB_PL_COLOR_SIZE+TB_PL_COLOR_SPACING ),
                TOP+TB_PL_TOP+(i/9)*( TB_PL_COLOR_SIZE+TB_PL_COLOR_SPACING),
                TB_PL_COLOR_SIZE, TB_PL_COLOR_SIZE );
        rb->lcd_set_foreground( ROCKPAINT_PALETTE );
        rb->lcd_drawrect(
                TB_PL_LEFT+(i%9)*( TB_PL_COLOR_SIZE+TB_PL_COLOR_SPACING ),
                TOP+TB_PL_TOP+(i/9)*( TB_PL_COLOR_SIZE+TB_PL_COLOR_SPACING),
                TB_PL_COLOR_SIZE, TB_PL_COLOR_SIZE );
    }

#define SEPARATOR( x, y ) \
    rb->lcd_set_foreground( COLOR_WHITE ); \
    rb->lcd_vline( x, TOP+y, TOP+y+TB_PL_HEIGHT-1 ); \
    rb->lcd_set_foreground( COLOR_DARKGRAY ); \
    rb->lcd_vline( x+1, TOP+y, TOP+y+TB_PL_HEIGHT-1 );
    SEPARATOR( TB_PL_LEFT + TB_PL_WIDTH - 1 + TB_SP_MARGIN, TB_PL_TOP );

    rb->lcd_bitmap_transparent( rockpaint, TB_TL_LEFT, TOP+TB_TL_TOP,
                                TB_TL_WIDTH, TB_TL_HEIGHT );
    rb->lcd_set_foreground(ROCKPAINT_PALETTE);
    rb->lcd_drawrect( TB_TL_LEFT+(TB_TL_SIZE+TB_TL_SPACING)*(tool/2),
                      TOP+TB_TL_TOP+(TB_TL_SIZE+TB_TL_SPACING)*(tool%2),
                      TB_TL_SIZE, TB_TL_SIZE );

    SEPARATOR( TB_TL_LEFT + TB_TL_WIDTH - 1 + TB_SP_MARGIN, TB_TL_TOP );

    rb->lcd_setfont( FONT_SYSFIXED );
    rb->lcd_putsxy( TB_MENU_LEFT, TOP+TB_MENU_TOP, "Menu" );
    rb->lcd_setfont( FONT_UI );
#undef TOP

    if( update ) rb->lcd_update();
}

static void toolbar( void )
{
    int button, i, j;
    restore_screen();
    draw_toolbars( false );
    y = LCD_HEIGHT-TB_HEIGHT/2;
    inv_cursor( true );
    while( 1 )
    {
        switch( button = rb->button_get( true ) )
        {
#ifdef HAVE_PAD_BUTTONS
            case ROCKPAINT_PAD_DRAW:
#endif
            case ROCKPAINT_DRAW:
#define TOP ( LCD_HEIGHT - TB_HEIGHT )
                if( y >= TOP + TB_SC_FG_TOP
                    && y < TOP + TB_SC_FG_TOP + TB_SC_SIZE
                    && x >= TB_SC_FG_LEFT
                    && x < TB_SC_FG_LEFT + TB_SC_SIZE )
                {
                    /* click on the foreground color */
                    rp_colors[drawcolor] = color_chooser( rp_colors[drawcolor] );
                }
                else if( y >= TOP + TB_SC_BG_TOP
                         && y < TOP + TB_SC_BG_TOP + TB_SC_SIZE
                         && x >= TB_SC_BG_LEFT
                         && x < TB_SC_BG_LEFT + TB_SC_SIZE )
                {
                    /* click on the background color */
                    i = drawcolor;
                    drawcolor = bgdrawcolor;
                    bgdrawcolor = i;
                }
                else if( y >= TOP + TB_PL_TOP
                         && y < TOP + TB_PL_TOP + TB_PL_HEIGHT
                         && x >= TB_PL_LEFT
                         && x < TB_PL_LEFT + TB_PL_WIDTH )
                {
                    /* click on the palette */
                    i = (x - TB_PL_LEFT)%(TB_PL_COLOR_SIZE+TB_PL_COLOR_SPACING);
                    j = (y - (TOP+TB_PL_TOP) )%(TB_PL_COLOR_SIZE+TB_PL_COLOR_SPACING);
                    if( i >= TB_PL_COLOR_SIZE || j >= TB_PL_COLOR_SIZE )
                        break;
                    i = ( x - TB_PL_LEFT )/(TB_PL_COLOR_SIZE+TB_PL_COLOR_SPACING);
                    j = ( y - (TOP+TB_PL_TOP) )/(TB_PL_COLOR_SIZE+TB_PL_COLOR_SPACING);
                    drawcolor = j*(TB_PL_COLOR_SIZE+TB_PL_COLOR_SPACING)+i;
                }
                else if( y >= TOP+TB_TL_TOP
                         && y < TOP + TB_TL_TOP + TB_TL_HEIGHT
                         && x >= TB_TL_LEFT
                         && x <= TB_TL_LEFT + TB_TL_WIDTH )
                {
                    /* click on the tools */
                    i = (x - TB_TL_LEFT ) % (TB_TL_SIZE+TB_TL_SPACING);
                    j = (y - (TOP+TB_TL_TOP) ) %(TB_TL_SIZE+TB_TL_SPACING);
                    if( i >= TB_TL_SIZE || j >= TB_TL_SIZE ) break;
                    i = ( x - TB_TL_LEFT )/(TB_TL_SIZE+TB_TL_SPACING);
                    j = ( y - (TOP+TB_TL_TOP) )/(TB_TL_SIZE+TB_TL_SPACING);
                    tool = i*2+j;
                    reset_tool();
                    if( tool == Text )
                    {
                        buffer->text.initialized = false;
                    }
                }
                else if( x >= TB_MENU_LEFT && y >= TOP+TB_MENU_TOP-2)
                {
                    /* menu button */
                    goto_menu();
                }
#undef TOP
                restore_screen();
                draw_toolbars( false );
                inv_cursor( true );
                break;

            case ROCKPAINT_LEFT:
            case ROCKPAINT_LEFT | BUTTON_REPEAT:
            case ROCKPAINT_RIGHT:
            case ROCKPAINT_RIGHT | BUTTON_REPEAT:
                inv_cursor(false);
                incdec_value(&x, &incdec_x,
                    (button&ROCKPAINT_RIGHT), (button&BUTTON_REPEAT));
                inv_cursor(true);
                break;

            case ROCKPAINT_UP:
            case ROCKPAINT_UP | BUTTON_REPEAT:
            case ROCKPAINT_DOWN:
            case ROCKPAINT_DOWN | BUTTON_REPEAT:
                inv_cursor(false);
                if (incdec_value(&y, &incdec_y,
                        (button&ROCKPAINT_DOWN), (button&BUTTON_REPEAT))
                    || y < LCD_HEIGHT-TB_HEIGHT)
                {
                    /* went out of region. exit toolbar. */
                    return;
                }
                inv_cursor(true);
                break;
#ifdef TS17_LARK
            case ROCKPAINT_MENU:
                /* the tap of on/off that opens the menu on the canvas opens
                 * it here too (the toolbar's Menu needs vol+) */
                goto_menu();
                restore_screen();
                draw_toolbars( false );
                inv_cursor( true );
                break;
#endif
#ifdef HAVE_PAD_BUTTONS
            case ROCKPAINT_PAD_QUIT:
            case ROCKPAINT_PAD_QUIT2:
#endif
            case ROCKPAINT_QUIT:
                if (state != State0)
                    break;
#ifdef HAVE_PAD_BUTTONS
            case ROCKPAINT_PAD_TOOLBAR:
            case ROCKPAINT_PAD_TOOLBAR2:
#endif
            case ROCKPAINT_TOOLBAR:
            case ROCKPAINT_TOOLBAR2:
                return;
        }
        if( quit ) return;
    }
}

static void inv_cursor(bool update)
{
    rb->lcd_set_foreground(COLOR_BLACK);
    rb->lcd_set_drawmode(DRMODE_COMPLEMENT);
    /* cross painting */
    rb->lcd_hline(x-4,x+4,y);
    rb->lcd_vline(x,y-4,y+4);
    rb->lcd_set_foreground(rp_colors[drawcolor]);
    rb->lcd_set_drawmode(DRMODE_SOLID);

    if( update ) rb->lcd_update();
}

static void restore_screen(void)
{
    rb->lcd_bitmap( save_buffer, 0, 0, COLS, ROWS );
    rb->lcd_set_drawmode(DRMODE_COMPLEMENT);
    rb->lcd_vline( img_width, 0, ROWS );
    rb->lcd_hline( 0, COLS, img_height );
    rb->lcd_drawpixel( img_width, img_height );
    rb->lcd_set_drawmode(DRMODE_SOLID);
}

static void clear_drawing(void)
{
    init_buffer();
    img_height = ROWS;
    img_width = COLS;
    rb->lcd_set_foreground( rp_colors[ bgdrawcolor ] );
    rb->lcd_fillrect( 0, 0, COLS, ROWS );
    rb->lcd_update();
}

static void goto_menu(void)
{
    int multi;
    int selected = 0;

    while( 1 )
    {
        switch( rb->do_menu( &main_menu, &selected, NULL, false ) )
        {
            case MAIN_MENU_NEW:
                clear_drawing();
                return;

            case MAIN_MENU_LOAD:
                if( browse( filename, MAX_PATH, "/" ) )
                {
                    if( load_bitmap( filename ) <= 0 )
                    {
                        rb->splashf( 1*HZ, "Error while loading %s",
                                    filename );
                        clear_drawing();
                    }
                    else
                    {
                        rb->splashf( 1*HZ, "Image loaded (%s)", filename );
                        restore_screen();
                        inv_cursor(true);
                        return;
                    }
                }
                break;

            case MAIN_MENU_SAVE:
                rb->lcd_set_foreground(COLOR_BLACK);
                if (!filename[0])
                    rb->strcpy(filename,"/");
                if( !rb->kbd_input( filename, MAX_PATH, NULL ) )
                {
                    if( !check_extention( filename, ".bmp" ) )
                        rb->strcat(filename, ".bmp");
                    save_bitmap( filename );
                    rb->splashf( 1*HZ, "File saved (%s)", filename );
                }
                break;

            case MAIN_MENU_SET_WIDTH:
                rb->set_int( "Set Width", "px", UNIT_INT, &img_width,
                             NULL, 1, 1, COLS, NULL );
                break;
            case MAIN_MENU_SET_HEIGHT:
                rb->set_int( "Set Height", "px", UNIT_INT, &img_height,
                             NULL, 1, 1, ROWS, NULL );
                break;
            case MAIN_MENU_BRUSH_SIZE:
                for(multi = 0; multi<4; multi++)
                    if(bsize == times_list[multi]) break;
                rb->set_option( "Brush Size", &multi, RB_INT, times_options, 4, NULL );
                if( multi >= 0 )
                    bsize = times_list[multi];
                break;

            case MAIN_MENU_BRUSH_SPEED:
                for(multi = 0; multi<3; multi++)
                    if(bspeed == times_list[multi]) break;
                rb->set_option( "Brush Speed", &multi, RB_INT, times_options, 3, NULL );
                if( multi >= 0 ) {
                    bspeed = times_list[multi];
                    incdec_x.step[0] = bspeed;
                    incdec_x.step[1] = bspeed * 4;
                    incdec_y.step[0] = bspeed;
                    incdec_y.step[1] = bspeed * 4;
                }
                break;

            case MAIN_MENU_COLOR:
                rp_colors[drawcolor] = color_chooser( rp_colors[drawcolor] );
                break;

            case MAIN_MENU_GRID_SIZE:
                for(multi = 0; multi<4; multi++)
                    if(gridsize == gridsize_list[multi]) break;
                rb->set_option( "Grid Size", &multi, RB_INT, gridsize_options, 4, NULL );
                if( multi >= 0 )
                    gridsize = gridsize_list[multi];
                break;

            case MAIN_MENU_PLAYBACK_CONTROL:
                if (!audio_buf)
                    playback_control( NULL );
                else
                    rb->splash(HZ, "Cannot restart playback");
                break;

            case MAIN_MENU_EXIT:
                restore_screen();
                quit=true;
                return;

            case MAIN_MENU_RESUME:
            default:
                restore_screen();
                return;
        }/* end switch */
    }/* end while */
}

static void reset_tool( void )
{
    prev_x = -1;
    prev_y = -1;
    prev_x2 = -1;
    prev_y2 = -1;
    prev_x3 = -1;
    prev_y3 = -1;
    /* reset state */
    state = State0;
    /* always preview color picker */
    preview = (tool == ColorPicker);
}

/* brush tool */
static void state_func_brush(void)
{
    if( state == State0 )
    {
        state = State1;
    }
    else
    {
        state = State0;
    }
}

/* fill tool */
static void state_func_fill(void)
{
    draw_fill( x, y );
    restore_screen();
}

/* select rectangle tool */
static void state_func_select(void)
{
    int mode;
    if( state == State0 )
    {
        prev_x = x;
        prev_y = y;
        preview = true;
        state = State1;
    }
    else if( state == State1 )
    {
        mode = rb->do_menu( &select_menu, NULL, NULL, false );
        switch( mode )
        {
            case SELECT_MENU_CUT:
            case SELECT_MENU_COPY:
                prev_x2 = x;
                prev_y2 = y;
                if( prev_x < x ) x = prev_x;
                if( prev_y < y ) y = prev_y;
                prev_x3 = abs(prev_x2 - prev_x);
                prev_y3 = abs(prev_y2 - prev_y);
                copy_to_clipboard();
                state = (mode == SELECT_MENU_CUT? State2: State3);
                break;

            case SELECT_MENU_INVERT:
                draw_invert( prev_x, prev_y, x, y );
                reset_tool();
                break;

            case SELECT_MENU_HFLIP:
                draw_hflip( prev_x, prev_y, x, y );
                reset_tool();
                break;

            case SELECT_MENU_VFLIP:
                draw_vflip( prev_x, prev_y, x, y );
                reset_tool();
                break;

            case SELECT_MENU_ROTATE90:
                draw_rot_90_deg( prev_x, prev_y, x, y, 1 );
                reset_tool();
                break;

            case SELECT_MENU_ROTATE180:
                draw_hflip( prev_x, prev_y, x, y );
                draw_vflip( prev_x, prev_y, x, y );
                reset_tool();
                break;

            case SELECT_MENU_ROTATE270:
                draw_rot_90_deg( prev_x, prev_y, x, y, -1 );
                reset_tool();
                break;

            case SELECT_MENU_CANCEL:
                reset_tool();
                break;

            default:
                break;
        }
        restore_screen();
    }
    else
    {
        preview = false;
        draw_paste_rectangle( prev_x, prev_y, prev_x2, prev_y2,
                              x, y, state == State2 );
        reset_tool();
        restore_screen();
    }
}

static void preview_select(void)
{
    if( state == State1 )
    {
        /* we are defining the selection */
        draw_select_rectangle( prev_x, prev_y, x, y );
    }
    else
    {
        /* we are pasting the selected data */
        draw_paste_rectangle( prev_x, prev_y, prev_x2, prev_y2,
                              x, y, state == State2 );
        draw_select_rectangle( x, y, x+prev_x3, y+prev_y3 );
    }
}

/* color picker tool */
static void state_func_picker(void)
{
    preview = false;
    color_picker( x, y );
    reset_tool();
}

static void preview_picker(void)
{
    color_picker( x, y );
}

/* curve tool */
static void state_func_curve(void)
{
    if( state == State0 )
    {
        prev_x = x;
        prev_y = y;
        preview = true;
        state = State1;
    }
    else if( state == State1 )
    {
        prev_x2 = x;
        prev_y2 = y;
        state = State2;
    }
    else if( state == State2 )
    {
        prev_x3 = x;
        prev_y3 = y;
        state = State3;
    }
    else
    {
        preview = false;
        draw_curve( prev_x, prev_y, prev_x2, prev_y2,
                   prev_x3, prev_y3, x, y );
        reset_tool();
        restore_screen();
    }
}

static void preview_curve(void)
{
    if( state == State1 )
    {
        draw_line( prev_x, prev_y, x, y );
    }
    else
    {
        draw_curve( prev_x, prev_y, prev_x2, prev_y2,
                   prev_x3, prev_y3, x, y );
    }
}

/* text tool */
static void state_func_text(void)
{
    draw_text( x, y );
}

/* tools which take 2 point */
static void preview_2point(void);
static void state_func_2point(void)
{
    if( state == State0 )
    {
        prev_x = x;
        prev_y = y;
        state = State1;
        preview = true;
    }
    else
    {
        preview = false;
        preview_2point();
        reset_tool();
        restore_screen();
    }
}

static void preview_2point(void)
{
    if( state == State1 )
    {
        switch( tool )
        {
            case Line:
                draw_line( prev_x, prev_y, x, y );
                break;
            case Rectangle:
                draw_rect( prev_x, prev_y, x, y );
                break;
            case RectangleFull:
                draw_rect_full( prev_x, prev_y, x, y );
                break;
            case Oval:
                draw_oval_empty( prev_x, prev_y, x, y );
                break;
            case OvalFull:
                draw_oval_full( prev_x, prev_y, x, y );
                break;
            case LinearGradient:
                linear_gradient( prev_x, prev_y, x, y );
                break;
            case RadialGradient:
                radial_gradient( prev_x, prev_y, x, y );
                break;
            default:
                break;
        }
        if( !preview )
        {
            reset_tool();
            restore_screen();
        }
    }
}

static const struct tool_func tools[14] = {
    [Brush]           = { state_func_brush,  NULL },
    [Fill]            = { state_func_fill,   NULL },
    [SelectRectangle] = { state_func_select, preview_select },
    [ColorPicker]     = { state_func_picker, preview_picker },
    [Line]            = { state_func_2point, preview_2point },
    [Unused]          = { NULL, NULL },
    [Curve]           = { state_func_curve,  preview_curve },
    [Text]            = { state_func_text,   NULL },
    [Rectangle]       = { state_func_2point, preview_2point },
    [RectangleFull]   = { state_func_2point, preview_2point },
    [Oval]            = { state_func_2point, preview_2point },
    [OvalFull]        = { state_func_2point, preview_2point },
    [LinearGradient]  = { state_func_2point, preview_2point },
    [RadialGradient]  = { state_func_2point, preview_2point },
};

static bool rockpaint_loop( void )
{
    int button = 0, i, j;
    bool bigstep;

    x = 10;
    toolbar();
    x = 0; y = 0;
    restore_screen();
    inv_cursor(true);

    while (!quit) {
        button = rb->button_get(true);
        bigstep = (button & BUTTON_REPEAT) && !(tool == Brush && state == State1);

        switch(button)
        {
#ifdef HAVE_PAD_BUTTONS
            case ROCKPAINT_PAD_QUIT:
            case ROCKPAINT_PAD_QUIT2:
#endif
            case ROCKPAINT_QUIT:
                if (state != State0)
                {
                    reset_tool();
                    restore_screen();
                    inv_cursor(true);
                }
                else
                {
                    rb->lcd_set_drawmode(DRMODE_SOLID);
                    return PLUGIN_OK;
                }
                break;

#ifdef HAVE_PAD_BUTTONS
            case ROCKPAINT_PAD_MENU:
#endif
            case ROCKPAINT_MENU:
                goto_menu();
                restore_screen();
                inv_cursor(true);
                break;

#ifdef HAVE_PAD_BUTTONS
            case ROCKPAINT_PAD_DRAW:
#endif
            case ROCKPAINT_DRAW:
                if( tools[tool].state_func )
                {
                    inv_cursor(false);
                    tools[tool].state_func();
                    inv_cursor(true);
                }
                break;

#ifdef HAVE_PAD_BUTTONS
            case ROCKPAINT_PAD_DRAW|BUTTON_REPEAT:
#endif
            case ROCKPAINT_DRAW|BUTTON_REPEAT:
                if( tool == Curve && state != State0 )
                {
                    /* 3 point bezier curve */
                    preview = false;
                    draw_curve( prev_x, prev_y, prev_x2, prev_y2,
                               -1, -1, x, y );
                    reset_tool();
                    restore_screen();
                    inv_cursor( true );
                }
                break;

#ifdef HAVE_PAD_BUTTONS
            case ROCKPAINT_PAD_TOOLBAR:
            case ROCKPAINT_PAD_TOOLBAR2:
#endif
            case ROCKPAINT_TOOLBAR:
            case ROCKPAINT_TOOLBAR2:
                i = x; j = y;
#ifdef HAVE_PAD_BUTTONS
                x = (button == ROCKPAINT_TOOLBAR2
                     || button == ROCKPAINT_PAD_TOOLBAR2) ? 110: 10;
#else
                x = (button == ROCKPAINT_TOOLBAR2) ? 110: 10;
#endif
                toolbar();
                x = i; y = j;
                restore_screen();
                inv_cursor(true);
                break;

            case ROCKPAINT_LEFT:
            case ROCKPAINT_LEFT | BUTTON_REPEAT:
            case ROCKPAINT_RIGHT:
            case ROCKPAINT_RIGHT | BUTTON_REPEAT:
                inv_cursor(false);
                incdec_value(&x, &incdec_x,
                    (button&ROCKPAINT_RIGHT), bigstep);
                inv_cursor(true);
                break;

            case ROCKPAINT_UP:
            case ROCKPAINT_UP | BUTTON_REPEAT:
            case ROCKPAINT_DOWN:
            case ROCKPAINT_DOWN | BUTTON_REPEAT:
                inv_cursor(false);
                if (incdec_value(&y, &incdec_y,
                        (button&ROCKPAINT_DOWN), bigstep)
                    && (button&ROCKPAINT_DOWN))
                {
                    toolbar();
                    restore_screen();
                }
                inv_cursor(true);
                break;

            default:
                if (rb->default_event_handler(button) == SYS_USB_CONNECTED)
                    return PLUGIN_USB_CONNECTED;
                break;
        }
        if( tool == Brush && state == State1 )
        {
            inv_cursor(false);
            draw_brush( x, y );
            inv_cursor(true);
        }
        if( preview && tools[tool].preview_func )
        {
            restore_screen();
            tools[tool].preview_func();
            inv_cursor( true );
        }
        if( gridsize > 0 )
        {
            show_grid( true );
            show_grid( false );
        }
    }

    return PLUGIN_OK;
}
#endif /* ROCKPAINT_TOUCH */

static int load_bitmap( const char *file )
{
#ifdef ROCKPAINT_TOUCH
    struct bitmap bm = { .width = 0 };
#else
    struct bitmap bm;
#endif
    bool ret;
    int i, j;
    fb_data color = rp_colors[ bgdrawcolor ];

    bm.data = (char*)save_buffer;
    ret = rb->read_bmp_file( file, &bm, ROWS*COLS*sizeof( fb_data ),
                             FORMAT_NATIVE, NULL );

#ifdef ROCKPAINT_TOUCH
    /* `ret` has lost the sign of an error, but the size is only set by a
     * file that could be read */
    if( bm.width <= 0 || bm.height <= 0 )
        return -1;
#endif
    if((bm.width > COLS ) || ( bm.height > ROWS ))
        return -1;

    img_width = bm.width;
    img_height = bm.height;
    for( i = bm.height-1; i >= 0; i-- )
    {
        rb->memmove( save_buffer+i*COLS, save_buffer+i*bm.width,
                        sizeof( fb_data )*bm.width );
        for( j = bm.width; j < COLS; j++ )
            save_buffer[j+i*COLS] = color;
    }
    for( i = bm.height*COLS; i < ROWS*COLS; i++ )
        save_buffer[i] = color;

    return ret;
}

static int save_bitmap( char *file )
{
    struct bitmap bm;
    int i;
    for(i = 0; i < img_height; i++)
    {
        rb->memcpy( buffer->clipboard+i*img_width, save_buffer+i*COLS,
                        sizeof( fb_data )*img_width );
    }
    bm.data = (char*)buffer->clipboard;
    bm.height = img_height;
    bm.width = img_width;
    bm.format = FORMAT_NATIVE;
    return save_bmp_file( file, &bm );
}

#ifdef ROCKPAINT_TOUCH
/***********************************************************************
 * Touch: the finger is the brush
 *
 * Everything is drawn into the picture itself. begin_edit() keeps the
 * picture as it was; a shape that follows the finger takes back what it drew
 * last from there and draws again, so what shows is always what will be
 * saved. The kept picture is also what Undo brings back.
 ***********************************************************************/

/* Colours mixed or picked from the picture have places of their own after
 * the palette: one for the brush, one for the paper */
#define PALETTE_COLORS 18
#define MIXED_COLOR(paper) (PALETTE_COLORS + (paper))

#define MAX_BRUSH 24
#define SHADES 128                  /* steps in a gradient */
#define CURVE_STEPS 32

#define NEW_PICTURE_DIR ""          /* the root: the name brings the slash */
/* The picture on the paper when Rockpaint is left without saving: a file for
 * the start without a picture, and one for each picture it was started with */
#define KEPT_FILE PLUGIN_APPS_DATA_DIR "/rockpaint.kept"
#define KEPT_FILE_OF PLUGIN_APPS_DATA_DIR "/rockpaint-%08lx.kept"
#define KEPT_FILE_NEW PLUGIN_APPS_DATA_DIR "/rockpaint.new"
#define KEPT_MAGIC 0x31545052       /* "RPT1" */

static const struct rect picture_area = { 0, 0, COLS, ROWS };

/* What the finger does after a shape, a text or a selection is in place */
static enum {
    MODE_PAINT, MODE_BEND, MODE_TEXT, MODE_SELECTION
} mode;

static struct {
    bool on_canvas;                 /* it landed on the picture */
    bool drawing;                   /* and has moved */
    int x, y;                       /* where it was last */
} finger;

static enum Tools tool_before_picker = Brush;
static bool unsaved, can_undo;
static int undo_width, undo_height; /* the kept picture's */

static struct { int x1, y1, x2, y2, bend_x, bend_y; } shape;

static struct {
    struct rect area;               /* where it is now */
    struct rect source;             /* where it was lifted from */
    bool lifted;                    /* the kept picture has it in `source` */
    bool copy;                      /* moving leaves the original */
} selection;

static struct {
    char string[MAX_TEXT];
    struct rect area;
} text;

static bool bar_hidden;             /* under a drag */

/* Where the picture's corner is on the screen. At 0, 0 the bar covers its
 * left side, and strokes from the top edge are Now Playing's; slid away from
 * both, all of that side can be drawn on. */
static bool slid;
static struct { int x, y; } view;

/* Draw a part of the picture again */
static void show(struct rect r)
{
    if (!rect_is_empty(r))
        ui_redraw_rect(rect_offset(r, view.x, view.y));
}

/* ---- painting ---- */

static fb_data pen;
static struct rect painted;         /* what has been painted since it was
                                     * last emptied */
static struct {
    int size;
    unsigned char inset[MAX_BRUSH]; /* of each row of a round brush */
} brush;

static void use_brush(int size)
{
    brush.size = MIN(size, MAX_BRUSH);
    for (int row = 0; row < brush.size; row++)
    {
        int down = 2 * row + 1 - brush.size;
        int inset = 0;

        while (down * down + (2 * inset + 1 - brush.size) *
               (2 * inset + 1 - brush.size) > brush.size * brush.size)
            inset++;
        brush.inset[row] = inset;
    }
}

static void add_painted(struct rect r)
{
    r = rect_intersection(r, picture_area);
    if (!rect_is_empty(r))
        painted = rect_is_empty(painted) ? r : rect_union(painted, r);
}

static void fill_row(int x, int y, int width, fb_data color)
{
    int end = MIN(x + width, COLS);

    if (y < 0 || y >= ROWS)
        return;
    for (x = MAX(x, 0); x < end; x++)
        save_buffer[y * COLS + x] = color;
}

static void fill_box(struct rect r, fb_data color)
{
    for (int y = r.y; y < rect_bottom(r); y++)
        fill_row(r.x, y, r.w, color);
    add_painted(r);
}

/* One touch of the brush: lines, boxes and ovals are made of these */
static void draw_pixel(int x, int y)
{
    x -= (brush.size - 1) / 2;
    y -= (brush.size - 1) / 2;
    for (int row = 0; row < brush.size; row++)
        fill_row(x + brush.inset[row], y + row,
                 brush.size - 2 * brush.inset[row], pen);
    add_painted((struct rect){ x, y, brush.size, brush.size });
}

/* ---- the kept picture ---- */

static void begin_edit(void)
{
    copy_to_clipboard();
    undo_width = img_width;
    undo_height = img_height;
    can_undo = unsaved = true;
    painted.w = 0;
}

static void put_back(struct rect r)
{
    r = rect_intersection(r, picture_area);
    for (int y = r.y; y < rect_bottom(r); y++)
        rb->memcpy(save_buffer + y * COLS + r.x,
                   buffer->clipboard + y * COLS + r.x,
                   MAX(r.w, 0) * sizeof(fb_data));
}

static void swap_int(int *a, int *b)
{
    int kept = *a;

    *a = *b;
    *b = kept;
}

/* The two pictures change places, so a second Undo is a redo */
static void undo(void)
{
    if (!can_undo)
        return;
    for (int i = 0; i < ROWS * COLS; i++)
    {
        fb_data now = save_buffer[i];
        save_buffer[i] = buffer->clipboard[i];
        buffer->clipboard[i] = now;
    }
    swap_int(&img_width, &undo_width);
    swap_int(&img_height, &undo_height);
    unsaved = true;
    ui_redraw();
}

/* The shared picture routines end with this: the next frame shows it */
static void restore_screen(void)
{
    ui_redraw();
}

/* Take back what was painted, paint it anew, show both places */
static void repaint(void (*paint)(void))
{
    struct rect before = painted;

    put_back(before);
    painted.w = 0;
    paint();
    show(before);
    show(painted);
}

/* ---- filling: the pixels of one colour around a point ---- */

static struct { struct rect box; fb_data color; } region;

static bool in_region(int x, int y)
{
    return buffer->region[y][x / 8] & (1 << (x % 8));
}

static bool can_join_region(int x, int y)
{
    return save_buffer[y * COLS + x] == region.color && !in_region(x, y);
}

/* Take the whole run of the colour around x; returns its last pixel */
static int join_run(int x, int y)
{
    int first = x;

    while (first > 0 && can_join_region(first - 1, y))
        first--;
    for (x = first; x < COLS && can_join_region(x, y); x++)
        buffer->region[y][x / 8] |= 1 << (x % 8);
    region.box = rect_union(region.box,
                            (struct rect){ first, y, x - first, 1 });
    return x - 1;
}

/* true: the row `to` took pixels that touch the region in the row `from` */
static bool spread_row(int from, int to)
{
    bool grew = false;

    if (to < 0 || to >= ROWS)
        return false;
    for (int x = 0; x < COLS; x++)
        if (in_region(x, from) && can_join_region(x, to))
        {
            x = join_run(x, to);
            grew = true;
        }
    return grew;
}

/* Sweeps down and up until no row grows. That needs a bit for a pixel, where
 * a stack of the places still to visit can need as much as the picture. */
static void find_region(int x, int y)
{
    static bool to_spread[ROWS];
    bool any = true;

    memset(buffer->region, 0, sizeof(buffer->region));
    memset(to_spread, 0, sizeof(to_spread));
    region.color = save_buffer[y * COLS + x];
    region.box = (struct rect){ x, y, 1, 1 };
    join_run(x, y);
    to_spread[y] = true;

    for (int step = 1; any; step = -step)
    {
        any = false;
        for (int row = step > 0 ? 0 : ROWS - 1; row >= 0 && row < ROWS;
             row += step)
        {
            if (!to_spread[row])
                continue;
            to_spread[row] = false;
            any = true;
            if (spread_row(row, row - 1))
                to_spread[row - 1] = true;
            if (spread_row(row, row + 1))
                to_spread[row + 1] = true;
        }
    }
}

static void fill_at(int x, int y)
{
    begin_edit();
    find_region(x, y);
    for (y = region.box.y; y < rect_bottom(region.box); y++)
        for (x = region.box.x; x < rect_right(region.box); x++)
            if (in_region(x, y))
                save_buffer[y * COLS + x] = rp_colors[drawcolor];
    show(region.box);
}

static fb_data hsv_pixel(int hue, int saturation, int value)
{
    int r, g, b;

    hsv2rgb(hue, saturation, value, &r, &g, &b);
    return LCD_RGBPACK(r, g, b);
}

static void pixel_to_hsv(fb_data color, int *hue, int *saturation, int *value)
{
    rgb2hsv(RGB_UNPACK_RED(color), RGB_UNPACK_GREEN(color),
            RGB_UNPACK_BLUE(color), hue, saturation, value);
}

/* From the paper's colour to the brush's */
static void load_shades(fb_data shades[SHADES])
{
    fb_data from = rp_colors[bgdrawcolor], to = rp_colors[drawcolor];
    int h1, s1, v1, h2, s2, v2;

    pixel_to_hsv(from, &h1, &s1, &v1);
    pixel_to_hsv(to, &h2, &s2, &v2);
    for (int i = 0; i < SHADES; i++)
        shades[i] = hsv_pixel(h1 + (h2 - h1) * i / (SHADES - 1),
                              s1 + (s2 - s1) * i / (SHADES - 1),
                              v1 + (v2 - v1) * i / (SHADES - 1));
    shades[0] = from;
    shades[SHADES - 1] = to;
}

/* The region found when the finger landed, shaded along the drag or in rings
 * around its start */
static void shade_region(void)
{
    static fb_data shades[SHADES];
    int across = shape.x2 - shape.x1, down = shape.y2 - shape.y1;
    int whole = across * across + down * down;

    if (whole == 0)
        return;
    load_shades(shades);
    for (int y = region.box.y; y < rect_bottom(region.box); y++)
        for (int x = region.box.x; x < rect_right(region.box); x++)
        {
            int dx = x - shape.x1, dy = y - shape.y1;
            int part = tool == LinearGradient ? across * dx + down * dy
                                              : dx * dx + dy * dy;
            if (in_region(x, y))
                save_buffer[y * COLS + x] =
                    shades[MAX(MIN(part, whole), 0) * (SHADES - 1) / whole];
        }
    show(region.box);
}

/* ---- shapes ---- */

static struct rect box_between(int x1, int y1, int x2, int y2)
{
    return (struct rect){ MIN(x1, x2), MIN(y1, y2),
                          abs(x2 - x1) + 1, abs(y2 - y1) + 1 };
}

static void draw_bent_line(void)
{
    const int all = CURVE_STEPS;
    int x = shape.x1, y = shape.y1;

    for (int i = 1; i <= all; i++)
    {
        int start = (all - i) * (all - i), bend = 2 * i * (all - i);
        int end = i * i;
        int next_x = (start * shape.x1 + bend * shape.bend_x +
                      end * shape.x2) / (all * all);
        int next_y = (start * shape.y1 + bend * shape.bend_y +
                      end * shape.y2) / (all * all);

        draw_line(x, y, next_x, next_y);
        x = next_x;
        y = next_y;
    }
}

static void draw_shape(void)
{
    switch (tool)
    {
        case Rectangle:
            draw_rect(shape.x1, shape.y1, shape.x2, shape.y2);
            break;
        case RectangleFull:
            fill_box(box_between(shape.x1, shape.y1, shape.x2, shape.y2),
                     pen);
            break;
        case Oval:
        case OvalFull:
            draw_oval(shape.x1, shape.y1, shape.x2, shape.y2,
                      tool == OvalFull);
            break;
        default:
            if (mode == MODE_BEND)
                draw_bent_line();
            else
                draw_line(shape.x1, shape.y1, shape.x2, shape.y2);
            break;
    }
}

static bool is_gradient(void)
{
    return tool == LinearGradient || tool == RadialGradient;
}

static void shape_begin(int x, int y)
{
    begin_edit();
    shape.x1 = shape.x2 = x;
    shape.y1 = shape.y2 = y;
    pen = rp_colors[drawcolor];
    use_brush(tool == OvalFull ? 1 : bsize);
    if (is_gradient())
        find_region(x, y);
}

static void shape_drag(int x, int y)
{
    shape.x2 = x;
    shape.y2 = y;
    if (is_gradient())
        shade_region();
    else
        repaint(draw_shape);
}

/* The curve's middle goes to the finger */
static void bend_drag(int x, int y)
{
    shape.bend_x = 2 * x - (shape.x1 + shape.x2) / 2;
    shape.bend_y = 2 * y - (shape.y1 + shape.y2) / 2;
    repaint(draw_shape);
}

/* ---- brush and eraser ---- */

static void stroke_begin(void)
{
    begin_edit();
    pen = rp_colors[tool == Eraser ? bgdrawcolor : drawcolor];
    use_brush(bsize);
}

static void stroke_to(int x, int y)
{
    painted.w = 0;
    draw_line(finger.x, finger.y, x, y);
    show(painted);
}

/* ---- Rockbox's own lists ---- */

/* The user's theme, with its title and Back, is on only while one shows */
static void theme_on(void)
{
    FOR_NB_SCREENS(i)
        rb->viewportmanager_theme_enable(i, true, NULL);
}

static void theme_off(void)
{
    FOR_NB_SCREENS(i)
        rb->viewportmanager_theme_undo(i, false);
    ui_redraw();
}

/* ---- text ---- */

static void draw_placed_text(void)
{
    rb->lcd_set_foreground(rp_colors[drawcolor]);
    buffer_putsxyofs(save_buffer, COLS, ROWS, text.area.x, text.area.y, 0,
                     text.string);
    add_painted(text.area);
}

static void measure_text(void)
{
    rb->font_getstringsize(text.string, &text.area.w, &text.area.h,
                           text_font);
}

static bool enter_text(void)
{
    return rb->kbd_input(text.string, sizeof(text.string), NULL) == 0 &&
           text.string[0];
}

static void text_at(int x, int y)
{
    text.string[0] = '\0';
    if (enter_text())
    {
        measure_text();
        text.area.x = MAX(MIN(x, COLS - text.area.w), 0);
        text.area.y = MAX(MIN(y - text.area.h / 2, ROWS - text.area.h), 0);
        begin_edit();
        mode = MODE_TEXT;
        ui_toast(ui_tr(ROCKPAINT_DRAG_TEXT));
        repaint(draw_placed_text);
    }
    ui_redraw();
}

static void set_text_font(int font)
{
    if (text_font != FONT_UI)
        rb->font_unload(text_font);
    text_font = font;
}

static void choose_font(void)
{
    char path[MAX_PATH];

    theme_on();
    bool chosen = browse_fonts(path, sizeof(path));
    theme_off();
    if (chosen)
    {
        int font = rb->font_load(path);
        if (font < 0)
            ui_toast(ui_tr(ROCKPAINT_BAD_FONT));
        else
            set_text_font(font);
        rb->lcd_setfont(FONT_UI);
    }
    measure_text();
    repaint(draw_placed_text);
}

/* ---- selection ---- */

static void draw_moved_selection(void)
{
    struct rect to = selection.area;
    const struct rect from = selection.source;

    if (!selection.copy)
        fill_box(from, rp_colors[bgdrawcolor]);
    add_painted(to);
    to = rect_intersection(to, picture_area);
    for (int y = to.y; y < rect_bottom(to); y++)
        rb->memcpy(save_buffer + y * COLS + to.x,
                   buffer->clipboard +
                       (from.y + y - selection.area.y) * COLS +
                       from.x + to.x - selection.area.x,
                   MAX(to.w, 0) * sizeof(fb_data));
}

/* The outline lies on the selection's own edge pixels */
static void redraw_selection(void)
{
    show(selection.area);
}

static void selection_move(int across, int down)
{
    struct rect moved = rect_offset(selection.area, across, down);

    /* some of it stays in reach of the finger */
    if (!rect_overlaps(moved, rect_inset(picture_area, ui_metrics.gap,
                                         ui_metrics.gap)))
        return;
    if (!selection.lifted)
    {
        begin_edit();
        selection.source = selection.area;
        selection.lifted = true;
    }
    redraw_selection();
    selection.area = moved;
    repaint(draw_moved_selection);
}

/* In it, or near enough to a small one for a finger */
static bool on_selection(int x, int y)
{
    return rect_contains(rect_inset(selection.area, -ui_metrics.gap,
                                    -ui_metrics.gap), x, y);
}

static void selection_drag_out(int x, int y)
{
    redraw_selection();
    selection.area = box_between(shape.x1, shape.y1, x, y);
    redraw_selection();
}

/* Turned about its middle, as draw_rot_90_deg() does it */
static void selection_turned(void)
{
    struct rect r = selection.area;
    int shift = (r.w - 1) / 2 - (r.h - 1) / 2;

    selection.area = rect_intersection(
        (struct rect){ r.x + shift, r.y - shift, r.h, r.w }, picture_area);
}

static void selection_change(void)
{
    enum { INVERT, LEFT_RIGHT, UP_DOWN, TURN_RIGHT, TURN_LEFT, TURN_OVER };
    static const ui_text_id changes[] = {
        [INVERT] = ROCKPAINT_INVERT,
        [LEFT_RIGHT] = ROCKPAINT_FLIP_ACROSS,
        [UP_DOWN] = ROCKPAINT_FLIP_DOWN,
        [TURN_RIGHT] = ROCKPAINT_TURN_RIGHT,
        [TURN_LEFT] = ROCKPAINT_TURN_LEFT,
        [TURN_OVER] = ROCKPAINT_TURN_OVER,
    };
    const char *names[ARRAYLEN(changes)];

    ui_tr_all(names, changes, ARRAYLEN(changes));
    int change = ui_choose(ui_tr(ROCKPAINT_SELECTION), names,
                           ARRAYLEN(names), -1);

    if (change < 0)
        return;
    /* the part moved over the edge of the picture is gone */
    selection.area = rect_intersection(selection.area, picture_area);
    selection.lifted = false;
    begin_edit();

    int x1 = selection.area.x, x2 = rect_right(selection.area) - 1;
    int y1 = selection.area.y, y2 = rect_bottom(selection.area) - 1;
    switch (change)
    {
        case INVERT:
            draw_invert(x1, y1, x2, y2);
            break;
        case LEFT_RIGHT:
            draw_vflip(x1, y1, x2, y2);     /* the names are the other way */
            break;
        case UP_DOWN:
            draw_hflip(x1, y1, x2, y2);
            break;
        case TURN_RIGHT:
        case TURN_LEFT:
            draw_rot_90_deg(x1, y1, x2, y2, change == TURN_RIGHT ? 1 : -1);
            selection_turned();
            break;
        case TURN_OVER:
            draw_hflip(x1, y1, x2, y2);
            draw_vflip(x1, y1, x2, y2);
            break;
    }
}

static void selection_erase(void)
{
    if (!selection.lifted)
        begin_edit();
    fill_box(selection.area, rp_colors[bgdrawcolor]);
    mode = MODE_PAINT;
}

/* ---- files ---- */

struct kept_header {
    uint32_t magic;
    int32_t width, height;
    char filename[MAX_PATH];
};

static char kept_file[MAX_PATH] = KEPT_FILE;    /* this start's */

static bool is_kept;                /* as it is now, by keep_picture() */

/* The older one stays until the new one is whole: the card may be full. One
 * whose picture is no longer on the card stays there: its name says nothing
 * of which that was. */
static bool keep_picture(void)
{
    static struct kept_header header;
    int file = rb->open(KEPT_FILE_NEW, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    bool written;

    if (file < 0)
        return false;
    header.magic = KEPT_MAGIC;
    header.width = img_width;
    header.height = img_height;
    rb->strlcpy(header.filename, filename, sizeof(header.filename));
    written = rb->write(file, &header, sizeof(header)) == sizeof(header) &&
              rb->write(file, save_buffer, sizeof(buffer->picture)) ==
                  (ssize_t)sizeof(buffer->picture);
    written = rb->close(file) == 0 && written;
    if (written && rb->rename(KEPT_FILE_NEW, kept_file) == 0)
        return true;
    rb->remove(KEPT_FILE_NEW);
    return false;
}

static bool load_kept_picture(void)
{
    static struct kept_header header;
    int file = rb->open(kept_file, O_RDONLY);
    bool complete;

    if (file < 0)
        return false;
    complete = rb->read(file, &header, sizeof(header)) == sizeof(header) &&
               header.magic == KEPT_MAGIC &&
               header.width > 0 && header.width <= COLS &&
               header.height > 0 && header.height <= ROWS &&
               rb->read(file, save_buffer, sizeof(buffer->picture)) ==
                   (ssize_t)sizeof(buffer->picture);
    rb->close(file);
    if (!complete)
        return false;
    img_width = header.width;
    img_height = header.height;
    rb->strlcpy(filename, header.filename, sizeof(filename));
    unsaved = true;
    return true;
}

static void clear_drawing(void)
{
    init_buffer();
    img_width = COLS;
    img_height = ROWS;
    filename[0] = '\0';
    unsaved = false;
}

static bool may_discard(void)
{
    return !unsaved || ui_confirm(ui_tr(ROCKPAINT_DISCARD));
}

static void new_picture(void)
{
    if (!may_discard())
        return;
    begin_edit();
    clear_drawing();
    ui_toast(ui_tr(ROCKPAINT_CLEARED));
}

static void open_picture(void)
{
    static char path[MAX_PATH];

    theme_on();
    bool chosen = browse(path, sizeof(path), "/");
    theme_off();
    if (!chosen || !may_discard())
        return;
    begin_edit();
    if (load_bitmap(path) <= 0)
    {
        put_back(picture_area);
        ui_toast(ui_tr(ROCKPAINT_CANT_OPEN));
        return;
    }
    rb->strlcpy(filename, path, sizeof(filename));
    unsaved = false;
}

static int write_bitmap(void)
{
    if (img_width < COLS)
    {
        can_undo = false;           /* the rows are packed in its place */
        return save_bitmap(filename);
    }
    struct bitmap picture = {
        .width = COLS, .height = img_height, .format = FORMAT_NATIVE,
        .data = (unsigned char *)save_buffer,
    };
    return save_bmp_file(filename, &picture);
}

static void write_picture(void)
{
    rb->splash(0, ui_tr(ROCKPAINT_SAVING));
    if (write_bitmap() <= 0)
    {
        ui_toast(ui_tr(ROCKPAINT_NOT_SAVED));
        return;
    }
    unsaved = false;
    ui_toast(ui_tr(ROCKPAINT_SAVED));
}

static void save_picture_as(void)
{
    static char path[MAX_PATH];

    if (filename[0])
        rb->strlcpy(path, filename, sizeof(path));
    else
        rb->create_numbered_filename(path, NEW_PICTURE_DIR, "picture_",
                                     ".bmp", 3 IF_CNFN_NUM_(, NULL));
    /* room for the extension */
    if (rb->kbd_input(path, sizeof(path) - 4, NULL) != 0 || !path[0])
        return;
    if (!check_extention(path, ".bmp"))
        rb->strlcat(path, ".bmp", sizeof(path));
    if (rb->strcmp(path, filename) && rb->file_exists(path) &&
        !ui_confirm(ui_tr(ROCKPAINT_REPLACE)))
        return;
    rb->strlcpy(filename, path, sizeof(filename));
    write_picture();
}

static void save_picture(void)
{
    if (filename[0])
        write_picture();
    else
        save_picture_as();
}

/* ---- the tools' looks ---- */

static const struct ui_stroke eraser_strokes[] = {
    { 12, 58, 52, 18 }, { 52, 18, 86, 48 }, { 86, 48, 50, 86 },
    { 50, 86, 34, 86 }, { 34, 86, 12, 58 }, { 32, 38, 66, 68 },
    { 50, 86, 90, 86 },
};
static const struct ui_stroke fill_strokes[] = {
    { 12, 54, 44, 22 }, { 44, 22, 76, 54 }, { 76, 54, 44, 86 },
    { 44, 86, 12, 54 }, { 12, 54, 76, 54 }, { 44, 22, 32, 10 },
    { 90, 64, 90, 82 },
};
static const struct ui_stroke line_strokes[] = { { 14, 86, 86, 14 } };
static const struct ui_stroke curve_strokes[] = {
    { 12, 84, 16, 58 }, { 16, 58, 28, 36 }, { 28, 36, 48, 26 },
    { 48, 26, 68, 34 }, { 68, 34, 82, 54 }, { 82, 54, 88, 84 },
};
static const struct ui_stroke box_strokes[] = {
    { 12, 20, 88, 20 }, { 88, 20, 88, 80 }, { 88, 80, 12, 80 },
    { 12, 80, 12, 20 },
};
static const struct ui_stroke text_strokes[] = {
    { 18, 18, 82, 18 }, { 50, 18, 50, 86 }, { 18, 18, 18, 30 },
    { 82, 18, 82, 30 }, { 38, 86, 62, 86 },
};
static const struct ui_stroke select_strokes[] = {
    { 12, 14, 30, 14 }, { 44, 14, 56, 14 }, { 70, 14, 88, 14 },
    { 12, 86, 30, 86 }, { 44, 86, 56, 86 }, { 70, 86, 88, 86 },
    { 12, 14, 12, 30 }, { 12, 44, 12, 56 }, { 12, 70, 12, 86 },
    { 88, 14, 88, 30 }, { 88, 44, 88, 56 }, { 88, 70, 88, 86 },
};
static const struct ui_stroke picker_strokes[] = {
    { 12, 88, 20, 66 }, { 20, 66, 54, 32 }, { 12, 88, 34, 80 },
    { 34, 80, 68, 46 }, { 44, 22, 78, 56 }, { 60, 40, 80, 20 },
    { 66, 46, 86, 26 }, { 80, 20, 86, 26 },
};

#define STROKES(array) .strokes = array, .stroke_count = ARRAYLEN(array)
static const struct {
    ui_text_id name;
    const struct ui_stroke *strokes;    /* NULL: draw_tool_icon() knows */
    int stroke_count;
} tool_looks[] = {
    [Brush]           = { .name = ROCKPAINT_BRUSH },
    [Fill]            = { .name = ROCKPAINT_FILL, STROKES(fill_strokes) },
    [SelectRectangle] = { .name = ROCKPAINT_SELECT, STROKES(select_strokes) },
    [ColorPicker]     = { .name = ROCKPAINT_PICK_COLOUR,
                          STROKES(picker_strokes) },
    [Line]            = { .name = ROCKPAINT_LINE, STROKES(line_strokes) },
    [Curve]           = { .name = ROCKPAINT_CURVE, STROKES(curve_strokes) },
    [Text]            = { .name = ROCKPAINT_TEXT, STROKES(text_strokes) },
    [Rectangle]       = { .name = ROCKPAINT_BOX, STROKES(box_strokes) },
    [RectangleFull]   = { .name = ROCKPAINT_SOLID_BOX },
    [Oval]            = { .name = ROCKPAINT_OVAL },
    [OvalFull]        = { .name = ROCKPAINT_SOLID_OVAL },
    [LinearGradient]  = { .name = ROCKPAINT_FADE },
    [RadialGradient]  = { .name = ROCKPAINT_GLOW },
    [Eraser]          = { .name = ROCKPAINT_ERASER, STROKES(eraser_strokes) },
};

static void draw_fade_icon(struct rect r, ui_color color)
{
    const int bands = 5;

    for (int i = 0; i < bands; i++)
        ui_fill_alpha(rect_column(r, i, bands, 0), color,
                      255 * (i + 1) / bands);
}

static void draw_glow_icon(struct rect r, ui_color color)
{
    const int rings = 4;

    for (int i = 0; i < rings; i++)
        ui_circle_alpha(rect_mid_x(r), rect_mid_y(r),
                        r.w / 2 * (rings - i) / rings, color, 90);
}

static void draw_tool_icon(struct rect r, enum Tools which, ui_color color)
{
    r = rect_centered(r, ui_metrics.icon, ui_metrics.icon);
    switch (which)
    {
        case Brush:
            ui_icon(r, UI_ICON_EDIT, color);
            break;
        case RectangleFull:
            ui_fill(rect_inset(r, 1, r.h / 6), color);
            break;
        case Oval:
            ui_ring(rect_mid_x(r), rect_mid_y(r), r.w / 2, 2, color);
            break;
        case OvalFull:
            ui_circle(rect_mid_x(r), rect_mid_y(r), r.w / 2, color);
            break;
        case LinearGradient:
            draw_fade_icon(r, color);
            break;
        case RadialGradient:
            draw_glow_icon(r, color);
            break;
        default:
            ui_strokes(r, tool_looks[which].strokes,
                       tool_looks[which].stroke_count, 2, color);
            break;
    }
}

static ui_color to_ui_color(fb_data color)
{
    return RGB_UNPACK_RED(color) << 16 | RGB_UNPACK_GREEN(color) << 8 |
           RGB_UNPACK_BLUE(color);
}

/* A colour in a ring, to be seen on any background */
static void draw_color_dot(int x, int y, int radius, fb_data color)
{
    ui_circle(x, y, radius, ui_colors.text_dim);
    ui_circle(x, y, radius - 1, ui_colors.background);
    ui_circle(x, y, radius - 2, to_ui_color(color));
}

/* ---- the tools screen ---- */

enum { ID_TOOLS = 100 };            /* and the tool's number */

static void choose_tool(enum Tools chosen)
{
    if (chosen == ColorPicker && tool != ColorPicker)
        tool_before_picker = tool;
    tool = chosen;
}

static void tools_draw(void)
{
    static const unsigned char order[] = {
        Brush, Eraser, Fill, Line, Curve, Text, Rectangle, RectangleFull,
        SelectRectangle, Oval, OvalFull, ColorPicker, LinearGradient,
        RadialGradient,
    };
    const int columns = LCD_WIDTH > LCD_HEIGHT ? 5 : 3;
    const int rows = (ARRAYLEN(order) + columns - 1) / columns;
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(ROCKPAINT_TOOLS), false);
    for (int i = 0; i < (int)ARRAYLEN(order); i++)
    {
        enum Tools which = order[i];
        struct rect cell = rect_cell(area, i % columns, columns,
                                     i / columns, rows, ui_metrics.gap / 2);
        ui_color color = which == tool ? ui_colors.accent : ui_colors.text;

        ui_card(cell, ID_TOOLS + which);
        if (which == tool)
            ui_outline_round(cell, ui_metrics.radius, 2, ui_colors.accent);
        ui_text(rect_cut_bottom(&cell, ui_metrics.text + 2),
                ui_tr(tool_looks[which].name), color, UI_CENTER);
        draw_tool_icon(cell, which, color);
    }
}

static bool tools_event(const struct ui_event *event)
{
    if (event->type != UI_ACTIVATE)
        return false;
    choose_tool(event->target - ID_TOOLS);
    ui_pop();
    return true;
}

static const struct ui_screen tools_screen = {
    .name = "tools", .draw = tools_draw, .event = tools_event,
};

/* ---- the brush size screen ---- */

static const unsigned char brush_sizes[] = { 1, 2, 4, 8, 14, MAX_BRUSH };

static void sizes_draw(void)
{
    const int columns = LCD_WIDTH > LCD_HEIGHT ? 3 : 2;
    const int rows = ARRAYLEN(brush_sizes) / columns;
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(ROCKPAINT_BRUSH_SIZE), false);
    for (int i = 0; i < (int)ARRAYLEN(brush_sizes); i++)
    {
        struct rect cell = rect_cell(area, i % columns, columns,
                                     i / columns, rows, ui_metrics.gap);
        int size = brush_sizes[i], half = cell.w / 4;
        int x = rect_mid_x(cell), y = rect_mid_y(cell);

        ui_card(cell, i + 1);
        if (size == bsize)
            ui_outline_round(cell, ui_metrics.radius, 2, ui_colors.accent);
        ui_line(x - half, y, x + half, y, size, ui_colors.text);
    }
}

static bool sizes_event(const struct ui_event *event)
{
    if (event->type != UI_ACTIVATE)
        return false;
    bsize = brush_sizes[event->target - 1];
    ui_pop();
    return true;
}

static const struct ui_screen sizes_screen = {
    .name = "sizes", .draw = sizes_draw, .event = sizes_event,
};

/* ---- the colour screens ---- */

enum { ID_COLOR_MIX = 1, ID_COLOR_ROLE = 10, ID_COLORS = 20 };

static int choosing_paper;          /* 0: the brush's colour, 1: the paper's */
static struct { int hue, saturation, value; } mix;
static struct rect mix_square, mix_hues;

static int *chosen_color(void)
{
    return choosing_paper ? &bgdrawcolor : &drawcolor;
}

static void colors_draw(void)
{
    const char *const roles[] = { ui_tr(ROCKPAINT_BRUSH),
                                  ui_tr(ROCKPAINT_PAPER) };
    const int cells = PALETTE_COLORS + 2;       /* Mix is two wide */
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(ROCKPAINT_COLOUR), false);
    ui_segments(rect_cut_top(&area, ui_metrics.target), roles, 2,
                choosing_paper, ID_COLOR_ROLE);
    rect_cut_top(&area, ui_metrics.gap);

    const int columns = MAX(area.w / ui_metrics.target, 2);
    const int rows = (cells + columns - 1) / columns;
    for (int i = 0; i < PALETTE_COLORS; i++)
    {
        struct rect cell = rect_cell(area, i % columns, columns,
                                     i / columns, rows, 2);

        ui_target(cell, ID_COLORS + i);
        if (i == *chosen_color())
            ui_fill_round(cell, ui_metrics.radius, ui_colors.accent);
        cell = rect_inset(cell, 3, 3);
        ui_fill_round(cell, ui_metrics.radius - 3, ui_colors.text_dim);
        ui_fill_round(rect_inset(cell, 1, 1), ui_metrics.radius - 4,
                      to_ui_color(rp_colors[i]));
    }

    struct rect last = rect_row(area, rows - 1, rows, 2);
    int used = PALETTE_COLORS - (rows - 1) * columns;
    if (used > 0)
        last = rect_union(rect_column(last, used, columns, 2),
                          rect_column(last, columns - 1, columns, 2));
    ui_button(rect_inset(last, 3, 3), ui_tr(ROCKPAINT_MIX),
              *chosen_color() >= PALETTE_COLORS ? UI_PRIMARY : UI_SECONDARY,
              ID_COLOR_MIX);
}

static const struct ui_screen mix_screen;

static bool colors_event(const struct ui_event *event)
{
    if (event->type != UI_ACTIVATE)
        return false;
    if (event->target == ID_COLOR_MIX)
        ui_replace(&mix_screen);
    else if (event->target >= ID_COLORS)
    {
        *chosen_color() = event->target - ID_COLORS;
        ui_pop();
    }
    else
        choosing_paper = event->target - ID_COLOR_ROLE;
    return true;
}

static const struct ui_screen colors_screen = {
    .name = "colours", .draw = colors_draw, .event = colors_event,
};

static ui_color hsv_color(int hue, int saturation, int value)
{
    int r, g, b;

    hsv2rgb(hue, saturation, value, &r, &g, &b);
    return r << 16 | g << 8 | b;
}

static void mix_enter(void)
{
    pixel_to_hsv(rp_colors[*chosen_color()], &mix.hue, &mix.saturation,
                 &mix.value);
}

/* Paler to the left, darker to the bottom */
static void draw_mix_square(void)
{
    const int cell = 4;

    for (int y = 0; y < mix_square.h; y += cell)
        for (int x = 0; x < mix_square.w; x += cell)
        {
            struct rect r = rect_intersection(mix_square, (struct rect){
                mix_square.x + x, mix_square.y + y, cell, cell });
            if (ui_visible(r))
                ui_fill(r, hsv_color(mix.hue, x * 255 / mix_square.w,
                                     255 - y * 255 / mix_square.h));
        }
}

static struct rect mix_marker(void)
{
    const int size = 20;
    int x = mix_square.x + mix.saturation * (mix_square.w - 1) / 255;
    int y = mix_square.y + (255 - mix.value) * (mix_square.h - 1) / 255;

    return (struct rect){ x - size / 2, y - size / 2, size, size };
}

static void draw_mix_hues(void)
{
    int marker = mix_hues.x + mix.hue * (mix_hues.w - 1) / 3600;

    for (int x = 0; x < mix_hues.w; x += 2)
        ui_fill((struct rect){ mix_hues.x + x, mix_hues.y, 2, mix_hues.h },
                hsv_color(x * 3600 / mix_hues.w, 255, 255));
    ui_fill((struct rect){ marker - 3, mix_hues.y - 3, 7, mix_hues.h + 6 },
            ui_colors.background);
    ui_fill((struct rect){ marker - 1, mix_hues.y - 3, 3, mix_hues.h + 6 },
            ui_colors.text);
}

static struct rect mix_bottom(struct rect *area)
{
    struct rect bottom = ui_cut_buttons(area);

    rect_cut_bottom(area, ui_metrics.gap * 3 / 2);
    return bottom;
}

static void mix_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(choosing_paper ? ROCKPAINT_PAPER_COLOUR
                                    : ROCKPAINT_BRUSH_COLOUR), false);
    struct rect bottom = mix_bottom(&area);
    mix_hues = rect_cut_bottom(&area, ui_metrics.target);
    rect_cut_bottom(&area, ui_metrics.gap * 3 / 2);
    mix_square = area;

    draw_mix_square();
    draw_mix_hues();
    struct rect marker = mix_marker();
    struct rect clip = ui_clip(mix_square);
    ui_ring(rect_mid_x(marker), rect_mid_y(marker), 9, 2, 0xFFFFFF);
    ui_ring(rect_mid_x(marker), rect_mid_y(marker), 7, 1, 0x000000);
    ui_clip_restore(clip);

    struct rect sample = rect_column(bottom, 0, 2, ui_metrics.gap);
    ui_fill_round(sample, ui_metrics.radius, ui_colors.text_dim);
    ui_fill_round(rect_inset(sample, 1, 1), ui_metrics.radius - 1,
                  hsv_color(mix.hue, mix.saturation, mix.value));
    ui_button(rect_column(bottom, 1, 2, ui_metrics.gap), ui_tr(ROCKPAINT_USE),
              UI_PRIMARY, ID_COLOR_MIX);
}

/* How far along `length` px the finger is, 0..max */
static int part_of(int position, int length, int max)
{
    return MAX(MIN(position, length - 1), 0) * max / (length - 1);
}

static bool mix_event(const struct ui_event *event)
{
    if (event->type == UI_ACTIVATE)
    {
        *chosen_color() = MIXED_COLOR(choosing_paper);
        rp_colors[MIXED_COLOR(choosing_paper)] =
            hsv_pixel(mix.hue, mix.saturation, mix.value);
        ui_pop();
        return true;
    }
    if (event->type != UI_TOUCH_DOWN && event->type != UI_TOUCH_DRAG)
        return false;
    if (rect_contains(mix_hues, event->start_x, event->start_y))
    {
        mix.hue = part_of(event->x - mix_hues.x, mix_hues.w, 3599);
        return true;
    }
    if (rect_contains(mix_square, event->start_x, event->start_y))
    {
        struct rect area = ui_screen_area();

        ui_redraw_rect(mix_marker());
        mix.saturation = part_of(event->x - mix_square.x, mix_square.w, 255);
        mix.value = 255 - part_of(event->y - mix_square.y, mix_square.h, 255);
        ui_redraw_rect(mix_marker());
        ui_redraw_rect(mix_bottom(&area));
        return true;
    }
    return false;
}

static const struct ui_screen mix_screen = {
    .name = "mix", .enter = mix_enter, .draw = mix_draw, .event = mix_event,
};

/* ---- the bar ---- */

enum {
    ID_BAR_TOOLS = 1, ID_BAR_COLOR, ID_BAR_SIZE, ID_BAR_UNDO, ID_BAR_SLIDE,
    ID_BAR_MENU,
    ID_DONE, ID_CANCEL, ID_TEXT_EDIT, ID_TEXT_FONT, ID_MOVE, ID_COPY,
    ID_CHANGE, ID_ERASE,
};

/* The bar is down the left side, where the Back swipe starts: a finger that
 * draws to the right then never starts one. In two columns on a panel too
 * low for one. */
enum { BAR_PLACES = 8 };

static int bar_columns(void)
{
    return LCD_HEIGHT * 10 / 9 >= BAR_PLACES * ui_metrics.target ? 1 : 2;
}

static struct rect bar_area(void)
{
    return (struct rect){ 0, 0, bar_columns() * ui_metrics.target + 2,
                          LCD_HEIGHT };
}

/* How far down it slides: below the top edge's swipes, with room for its
 * name */
static int slid_top(void)
{
#ifdef HAVE_TOUCH_GESTURES
    return rb->transition_edge_zone();
#else
    return ui_metrics.text + 2 * ui_metrics.gap;
#endif
}

static void slide_picture(bool away)
{
    slid = away;
    view.x = away ? bar_area().w : 0;
    view.y = away ? slid_top() : 0;
}

/* One place in the bar as a button; *color is for what is drawn on it */
static struct rect bar_button(int place, bool selected, int id,
                              ui_color *color)
{
    struct rect bar = bar_area();
    int columns = bar_columns(), rows = BAR_PLACES / columns;

    rect_cut_right(&bar, 1);
    struct rect r = rect_cell(bar, place / rows, columns, place % rows, rows,
                              0);
    ui_target(r, id);
    if (selected || ui_is_pressed(id))
        ui_fill_round(rect_inset(r, 1, 1), ui_metrics.radius,
                      selected ? ui_colors.accent : ui_colors.surface_high);
    *color = selected ? ui_colors.on_accent : ui_colors.text;
    return r;
}

static void draw_bar_icon(int place, enum ui_icon icon, bool selected, int id)
{
    ui_color color;
    struct rect r = bar_button(place, selected, id, &color);

    ui_icon(rect_centered(r, ui_metrics.icon, ui_metrics.icon), icon, color);
}

static void draw_bar_label(int place, const char *label, bool selected,
                           int id)
{
    ui_color color;
    struct rect r = bar_button(place, selected, id, &color);

    ui_text(r, label, color, UI_CENTER);
}

static void draw_bar_tool(int place, enum Tools which)
{
    ui_color color;
    struct rect r = bar_button(place, tool == which, ID_TOOLS + which,
                               &color);

    draw_tool_icon(r, which, color);
}

/* The other tools: the one in use, else four squares */
static void draw_bar_tools(int place)
{
    bool other = tool != Brush && tool != Eraser;
    ui_color color;
    struct rect r = bar_button(place, other, ID_BAR_TOOLS, &color);

    if (other)
    {
        draw_tool_icon(r, tool, color);
        return;
    }
    r = rect_centered(r, ui_metrics.icon - 4, ui_metrics.icon - 4);
    for (int i = 0; i < 4; i++)
        ui_fill_round(rect_cell(r, i % 2, 2, i / 2, 2, 4), 2, color);
}

static void draw_bar_color(int place)
{
    ui_color color;
    struct rect r = bar_button(place, false, ID_BAR_COLOR, &color);
    int x = rect_mid_x(r), y = rect_mid_y(r);

    draw_color_dot(x + 8, y + 7, 9, rp_colors[bgdrawcolor]);
    draw_color_dot(x - 3, y - 2, 13, rp_colors[drawcolor]);
}

/* A stroke as thick as the brush's, but always a stroke: a dot would look
 * like one more colour */
static void draw_bar_size(int place)
{
    ui_color color;
    struct rect r = bar_button(place, false, ID_BAR_SIZE, &color);
    int x = rect_mid_x(r), y = rect_mid_y(r);
    int thickness = MIN(bsize, ui_metrics.icon / 2);
    int half = (ui_metrics.icon - thickness) / 2;

    ui_line(x - half, y, x + half, y, thickness, color);
}

static void draw_bar_undo(int place)
{
    ui_color color;
    struct rect r = bar_button(place, false, ID_BAR_UNDO, &color);

    ui_icon(rect_centered(r, ui_metrics.icon, ui_metrics.icon), UI_ICON_UNDO,
            can_undo ? color : ui_colors.outline);
}

/* An arrow the way the picture goes, away from its corner or back to it */
static void draw_bar_slide(int place)
{
    static const struct ui_stroke away[] = {
        { 14, 44, 14, 14 }, { 14, 14, 44, 14 },
        { 34, 34, 84, 84 }, { 84, 84, 84, 52 }, { 84, 84, 52, 84 },
    };
    static const struct ui_stroke back[] = {
        { 14, 90, 14, 10 }, { 10, 14, 90, 14 },
        { 84, 84, 32, 32 }, { 32, 32, 32, 62 }, { 32, 32, 62, 32 },
    };
    ui_color color;
    struct rect r = bar_button(place, false, ID_BAR_SLIDE, &color);

    ui_strokes(rect_centered(r, ui_metrics.icon, ui_metrics.icon),
               slid ? back : away, ARRAYLEN(away), 2, color);
}

static void draw_bar_painting(void)
{
    draw_bar_tool(0, Brush);
    draw_bar_tool(1, Eraser);
    draw_bar_tools(2);
    draw_bar_color(3);
    draw_bar_size(4);
    draw_bar_undo(5);
    draw_bar_slide(6);
    draw_bar_icon(7, UI_ICON_MORE, false, ID_BAR_MENU);
}

/* What can be done with what was just put in place */
static void draw_bar_placing(void)
{
    draw_bar_icon(0, UI_ICON_CHECK, true, ID_DONE);
    draw_bar_icon(1, UI_ICON_CLOSE, false, ID_CANCEL);
    if (mode == MODE_TEXT)
    {
        draw_bar_icon(2, UI_ICON_EDIT, false, ID_TEXT_EDIT);
        draw_bar_label(3, "Aa", false, ID_TEXT_FONT);
    }
    else if (mode == MODE_SELECTION)
    {
        draw_bar_label(2, ui_tr(ROCKPAINT_MOVE), !selection.copy, ID_MOVE);
        draw_bar_label(3, ui_tr(ROCKPAINT_COPY), selection.copy, ID_COPY);
        draw_bar_icon(4, UI_ICON_TRASH, false, ID_ERASE);
        draw_bar_icon(5, UI_ICON_MORE, false, ID_CHANGE);
    }
}

static void draw_bar(void)
{
    struct rect bar = bar_area();

    ui_fill(bar, ui_colors.background);
    ui_fill(rect_cut_right(&bar, 1), ui_colors.outline);
    if (mode == MODE_PAINT)
        draw_bar_painting();
    else
        draw_bar_placing();
}

/* The strip over the picture when it is slid away: its name */
static void draw_name(void)
{
    struct rect strip = { view.x, 0, LCD_WIDTH - view.x, view.y };
    const char *name = rb->strrchr(filename, '/');

    ui_text(rect_inset(strip, ui_metrics.gap, 0),
            name ? name + 1 : ui_tr(ROCKPAINT_NEW_PICTURE),
            ui_colors.text_dim, UI_LEFT);
}

/* ---- the canvas ---- */

static void draw_grid(void)
{
    const ui_color color = 0x808080;
    const int opacity = 130;

    if (gridsize == 0)
        return;
    for (int x = gridsize; x < img_width; x += gridsize)
        ui_fill_alpha((struct rect){ view.x + x, view.y, 1, img_height },
                      color, opacity);
    for (int y = gridsize; y < img_height; y += gridsize)
        ui_fill_alpha((struct rect){ view.x, view.y + y, img_width, 1 },
                      color, opacity);
}

/* What a smaller picture leaves out */
static void draw_outside(void)
{
    struct rect rest = rect_offset(picture_area, view.x, view.y);
    struct rect picture = rect_cut_top(&rest, img_height);

    ui_fill_alpha(rest, ui_colors.outline, 200);
    rect_cut_left(&picture, img_width);
    ui_fill_alpha(picture, ui_colors.outline, 200);
}

/* Black and white dashes, to be seen on every picture */
static void draw_selection(void)
{
    const int dash = 4;
    struct rect r = rect_offset(selection.area, view.x, view.y);

    for (int i = 0; i < r.w; i += dash)
    {
        ui_color color = i / dash % 2 ? 0xFFFFFF : 0x000000;
        int length = MIN(dash, r.w - i);
        ui_fill((struct rect){ r.x + i, r.y, length, 1 }, color);
        ui_fill((struct rect){ r.x + i, rect_bottom(r) - 1, length, 1 },
                color);
    }
    for (int i = 0; i < r.h; i += dash)
    {
        ui_color color = i / dash % 2 ? 0xFFFFFF : 0x000000;
        int length = MIN(dash, r.h - i);
        ui_fill((struct rect){ r.x, r.y + i, 1, length }, color);
        ui_fill((struct rect){ rect_right(r) - 1, r.y + i, 1, length },
                color);
    }
}

static void draw_all(void)
{
    if (slid)
        draw_name();
    ui_image(rect_offset(picture_area, view.x, view.y), save_buffer, COLS);
    draw_outside();
    draw_grid();
    if (mode == MODE_SELECTION)
        draw_selection();
    if (!bar_hidden)
        draw_bar();
}

/* The bar is at the left in every language: see bar_columns() */
static void canvas_draw(void)
{
    bool mirrored = ui_mirror_pause();

    draw_all();
    ui_mirror_resume(mirrored);
}

/* What was put in place stays there */
static void finish_mode(void)
{
    mode = MODE_PAINT;
    ui_redraw();
}

static void pick_color(int x, int y)
{
    rp_colors[MIXED_COLOR(0)] = save_buffer[y * COLS + x];
    drawcolor = MIXED_COLOR(0);
    ui_redraw_rect(bar_area());
}

static void canvas_tap(int x, int y)
{
    if (mode == MODE_SELECTION && !on_selection(x, y))
        finish_mode();
    if (mode != MODE_PAINT)
        return;
    switch (tool)
    {
        case Brush:
        case Eraser:
            stroke_begin();
            finger.x = x;
            finger.y = y;
            stroke_to(x, y);
            break;
        case Fill:
            fill_at(x, y);
            break;
        case ColorPicker:
            pick_color(x, y);
            tool = tool_before_picker;
            break;
        case Text:
            text_at(x, y);
            break;
        default:
            break;
    }
    ui_redraw_rect(bar_area());         /* Undo */
}

static void drag_begin(int x, int y)
{
    finger.drawing = true;
    finger.x = x;
    finger.y = y;
    if (mode == MODE_SELECTION && !on_selection(x, y))
        finish_mode();
    if (mode != MODE_PAINT)
        return;
    switch (tool)
    {
        case Brush:
        case Eraser:
            stroke_begin();
            break;
        case SelectRectangle:
            shape.x1 = x;
            shape.y1 = y;
            selection.area = (struct rect){ x, y, 1, 1 };
            selection.lifted = false;
            break;
        case Fill:
        case Text:
        case ColorPicker:
            break;
        default:
            shape_begin(x, y);
            break;
    }
}

static void drag_paint(int x, int y)
{
    switch (tool)
    {
        case Brush:
        case Eraser:
            stroke_to(x, y);
            break;
        case SelectRectangle:
            selection_drag_out(x, y);
            break;
        case ColorPicker:
            pick_color(x, y);
            break;
        case Fill:
        case Text:
            break;
        default:
            shape_drag(x, y);
            break;
    }
}

static void drag_to(int x, int y)
{
    /* the part of the picture under the bar is in reach of every drag */
    if (!bar_hidden && !slid && x < bar_area().w)
    {
        bar_hidden = true;
        ui_redraw_rect(bar_area());
    }
    switch (mode)
    {
        case MODE_PAINT:
            drag_paint(x, y);
            break;
        case MODE_BEND:
            bend_drag(x, y);
            break;
        case MODE_TEXT:
            text.area = rect_offset(text.area, x - finger.x, y - finger.y);
            repaint(draw_placed_text);
            break;
        case MODE_SELECTION:
            selection_move(x - finger.x, y - finger.y);
            break;
    }
    finger.x = x;
    finger.y = y;
}

static void drag_end(void)
{
    finger.drawing = false;
    bar_hidden = false;
    ui_redraw_rect(bar_area());
    if (mode != MODE_PAINT)
        return;
    if (tool == Curve)
    {
        mode = MODE_BEND;
        shape.bend_x = (shape.x1 + shape.x2) / 2;
        shape.bend_y = (shape.y1 + shape.y2) / 2;
        ui_toast(ui_tr(ROCKPAINT_BEND));
    }
    else if (tool == SelectRectangle)
    {
        mode = MODE_SELECTION;
        ui_toast(ui_tr(ROCKPAINT_DRAG_SELECTION));
    }
    else if (tool == ColorPicker)
        tool = tool_before_picker;
}

static void canvas_touch(const struct ui_event *event)
{
    /* on the picture */
    int x = event->x - view.x, y = event->y - view.y;
    int start_x = event->start_x - view.x, start_y = event->start_y - view.y;
    const int still = ui_metrics.gap;

    if (event->type == UI_TOUCH_DOWN)
    {
        finger.on_canvas = event->x >= bar_area().w &&
                           rect_contains(picture_area, x, y);
        finger.drawing = false;
        return;
    }
    if (!finger.on_canvas)
        return;
    x = MAX(MIN(x, COLS - 1), 0);
    y = MAX(MIN(y, ROWS - 1), 0);
    if (event->type == UI_TOUCH_DRAG)
    {
        if (!finger.drawing)
            drag_begin(start_x, start_y);
        drag_to(x, y);
    }
    else if (finger.drawing)
        drag_end();
    /* else a tap, a long one too; not the end of a swipe from an edge */
    else if (abs(x - start_x) < still && abs(y - start_y) < still)
        canvas_tap(x, y);
}

static void choose_grid(void)
{
    static const unsigned char sizes[] = { 0, 5, 10, 20 };
    const char *const names[] = {
        ui_tr(ROCKPAINT_NO_GRID), ui_tr(ROCKPAINT_GRID_5),
        ui_tr(ROCKPAINT_GRID_10), ui_tr(ROCKPAINT_GRID_20),
    };
    int now = 0;

    while (sizes[now] != gridsize)
        now++;
    now = ui_choose(ui_tr(ROCKPAINT_GRID), names, ARRAYLEN(names), now);
    if (now >= 0)
        gridsize = sizes[now];
}

static void choose_length(const char *title, int *length, int max)
{
    int before = *length;

    theme_on();
    rb->set_int(title, "px", UNIT_INT, length, NULL, 1, 1, max, NULL);
    theme_off();
    if (*length != before)
        unsaved = true;
}

static void canvas_menu(void)
{
    enum { NEW, OPEN, SAVE, SAVE_AS, GRID, WIDTH, HEIGHT };
    static const ui_text_id entries[] = {
        [NEW] = ROCKPAINT_NEW, [OPEN] = UI_OPEN, [SAVE] = LANG_SAVE,
        [SAVE_AS] = ROCKPAINT_SAVE_AS, [GRID] = ROCKPAINT_GRID,
        [WIDTH] = ROCKPAINT_WIDTH, [HEIGHT] = ROCKPAINT_HEIGHT,
    };
    const char *names[ARRAYLEN(entries)];
    const struct ui_app_menu menu = {
        .title = ui_tr(ROCKPAINT_NAME), .entries = names,
        .count = ARRAYLEN(names), .help = ui_tr(ROCKPAINT_HELP),
    };

    ui_tr_all(names, entries, ARRAYLEN(entries));
    switch (ui_app_menu(&menu))
    {
        case NEW:
            new_picture();
            break;
        case OPEN:
            open_picture();
            break;
        case SAVE:
            save_picture();
            break;
        case SAVE_AS:
            save_picture_as();
            break;
        case GRID:
            choose_grid();
            break;
        case WIDTH:
            choose_length(ui_tr(ROCKPAINT_WIDTH), &img_width, COLS);
            break;
        case HEIGHT:
            choose_length(ui_tr(ROCKPAINT_HEIGHT), &img_height, ROWS);
            break;
    }
}

static void canvas_activate(int id)
{
    switch (id)
    {
        case ID_BAR_COLOR:
            choosing_paper = 0;
            ui_push(&colors_screen);
            break;
        case ID_BAR_SIZE:
            ui_push(&sizes_screen);
            break;
        case ID_BAR_UNDO:
            undo();
            break;
        case ID_BAR_SLIDE:
            slide_picture(!slid);
            break;
        case ID_BAR_MENU:
            canvas_menu();
            break;
        case ID_BAR_TOOLS:
            ui_push(&tools_screen);
            break;
        case ID_DONE:
            finish_mode();
            break;
        case ID_CANCEL:
            if (mode != MODE_SELECTION || selection.lifted)
            {
                undo();
                can_undo = false;
            }
            finish_mode();
            break;
        case ID_TEXT_EDIT:
            enter_text();
            measure_text();
            repaint(draw_placed_text);
            break;
        case ID_TEXT_FONT:
            choose_font();
            break;
        case ID_ERASE:
            selection_erase();
            break;
        case ID_CHANGE:
            selection_change();
            break;
        case ID_MOVE:
        case ID_COPY:
            selection.copy = id == ID_COPY;
            if (selection.lifted)
                repaint(draw_moved_selection);
            break;
        default:
            choose_tool(id - ID_TOOLS);
            break;
    }
    ui_redraw();
}

/* A stroke can turn out to be a swipe: don't take a picture being drawn away
 * without asking */
static bool canvas_back(void)
{
    if (mode != MODE_PAINT)
    {
        finish_mode();
        return true;
    }
    if (!unsaved)
        return false;
    if (!ui_confirm(ui_tr(ROCKPAINT_LEAVE)))
        return true;
    is_kept = keep_picture();
    if (!is_kept)
        ui_toast(ui_tr(ROCKPAINT_NOT_KEPT));
    return !is_kept;
}

static bool canvas_event(const struct ui_event *event)
{
    switch (event->type)
    {
        case UI_TOUCH_DOWN:
        case UI_TOUCH_DRAG:
        case UI_TOUCH_UP:
        case UI_TOUCH_TAP:
            canvas_touch(event);
            return false;           /* it has asked for what changed */
        case UI_ACTIVATE:
            canvas_activate(event->target);
            return true;
        case UI_KEY_MENU:
            finish_mode();
            canvas_menu();
            return true;
        case UI_KEY_BACK:
            return canvas_back();
        default:
            return false;
    }
}

static const struct ui_screen canvas_screen = {
    .name = "canvas", .draw = canvas_draw, .event = canvas_event,
};

static void leave_rockpaint(enum plugin_status status)
{
    if (!unsaved)
        rb->remove(kept_file);
    else if (!is_kept && !keep_picture() && status != PLUGIN_USB_CONNECTED &&
             status != PLUGIN_POWEROFF)
        ui_splash(2 * HZ, ui_tr(ROCKPAINT_NOT_KEPT));
    set_text_font(FONT_UI);
}

/* The picture to start with: the one kept, else the one asked for, else none.
 * Undo goes from the one kept to the one asked for. */
static void first_picture(const char *path)
{
    bool opened = path && load_bitmap(path) > 0;

    if (path)
        rb->snprintf(kept_file, sizeof(kept_file), KEPT_FILE_OF, (unsigned long)
                     rb->crc_32(path, rb->strlen(path), 0xffffffff));
    if (opened)
        rb->strlcpy(filename, path, sizeof(filename));
    else
        clear_drawing();
    begin_edit();
    unsaved = load_kept_picture();
    can_undo = unsaved && opened;
    if (unsaved)
        return;
    put_back(picture_area);
    if (path && !opened)
        ui_toast(ui_tr(ROCKPAINT_CANT_OPEN));
}

static enum plugin_status run_rockpaint(const char *path)
{
    static const struct ui_app rockpaint_app = {
        .name = "rockpaint", .first = &canvas_screen,
        .leave = leave_rockpaint, .uses_plugin_buffer = true,
        .texts = &rockpaint_texts,
    };

    save_buffer = buffer->picture;
    rb->lcd_set_backdrop(NULL);
    first_picture(path);
    return ui_run(&rockpaint_app);
}
#endif /* ROCKPAINT_TOUCH */

enum plugin_status plugin_start(const void* parameter)
{
    size_t buffer_size;
    unsigned char *temp;
#ifdef ROCKPAINT_TOUCH
    ui_texts_load(&rockpaint_texts);
    temp = ui_plugin_memory(&buffer_size);
#else
    temp = rb->plugin_get_buffer(&buffer_size);
#endif
    if (buffer_size < sizeof(*buffer) + 3)
    {
        /* steal from audiobuffer if plugin buffer is too small */
        temp = rb->plugin_get_audio_buffer(&buffer_size);
        if (buffer_size < sizeof(*buffer) + 3)
        {
#ifdef ROCKPAINT_TOUCH
            rb->splash(HZ, ui_tr(ROCKPAINT_NO_MEMORY));
#else
            rb->splash(HZ, "Not enough memory");
#endif
            return PLUGIN_ERROR;
        }
        audio_buf = true;
    }
    buffer = (union buf*) (((uintptr_t)temp + 3) & ~3);

#ifdef ROCKPAINT_TOUCH
    return run_rockpaint( parameter );
#else
    rb->lcd_set_foreground(COLOR_WHITE);
    rb->lcd_set_backdrop(NULL);
    rb->lcd_fillrect(0,0,LCD_WIDTH,LCD_HEIGHT);
    rb->splash( HZ/2, "Rock Paint");

    rb->lcd_clear_display();

    filename[0] = '\0';

    if( parameter )
    {
        if( load_bitmap( parameter ) <= 0 )
        {
            rb->splash( 1*HZ, "File Open Error");
            clear_drawing();
        }
        else
        {
            rb->splashf( 1*HZ, "Image loaded (%s)", (char *)parameter );
            restore_screen();
            rb->strcpy( filename, parameter );
        }
    }
    else
    {
        clear_drawing();
    }
    inv_cursor(true);

    return rockpaint_loop();
#endif /* ROCKPAINT_TOUCH */
}
