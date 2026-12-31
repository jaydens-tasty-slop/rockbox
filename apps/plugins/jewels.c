/***************************************************************************
*             __________               __   ___.
*   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
*   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
*   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
*   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
*                     \/            \/     \/    \/            \/
*
* Copyright (C) 2005 Adam Boot
*
* Color graphics from Gweled (http://sebdelestaing.free.fr/gweled/)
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
#include "lib/highscore.h"

/* Touch players with the plugin UI library: drag a jewel (below) */
#if defined(HAVE_TOUCHSCREEN) && defined(HAVE_MODERN_PLUGINS)
#define NATIVE_TOUCH
#include "lib/ui/ui.h"
#include "lang.h"
#include "plugintexts/jewels.h"
#include "plugintexts/jewels_english.h"
#else
#include "lib/display_text.h"
#include "lib/playback_control.h"
#include "pluginbitmaps/jewels.h"

/* button definitions */
#if (CONFIG_KEYPAD == IRIVER_H100_PAD) || (CONFIG_KEYPAD == IRIVER_H300_PAD)
#define JEWELS_UP     BUTTON_UP
#define JEWELS_DOWN   BUTTON_DOWN
#define JEWELS_LEFT   BUTTON_LEFT
#define JEWELS_RIGHT  BUTTON_RIGHT
#define JEWELS_SELECT BUTTON_SELECT
#define JEWELS_CANCEL BUTTON_OFF
#define JEWELS_RC_CANCEL BUTTON_RC_STOP
#define HK_SELECT "SELECT"
#define HK_CANCEL "OFF"

#elif (CONFIG_KEYPAD == IPOD_4G_PAD) || \
      (CONFIG_KEYPAD == IPOD_1G2G_PAD)
#define JEWELS_SCROLLWHEEL
#define JEWELS_UP     BUTTON_MENU
#define JEWELS_DOWN   BUTTON_PLAY
#define JEWELS_LEFT   BUTTON_LEFT
#define JEWELS_RIGHT  BUTTON_RIGHT
#define JEWELS_PREV   BUTTON_SCROLL_BACK
#define JEWELS_NEXT   BUTTON_SCROLL_FWD
#define JEWELS_SELECT BUTTON_SELECT
#define JEWELS_CANCEL (BUTTON_SELECT | BUTTON_REPEAT)
#define HK_SELECT "SELECT"
#define HK_CANCEL "Long SELECT"

#elif (CONFIG_KEYPAD == IPOD_3G_PAD)
#define JEWELS_LEFT   BUTTON_LEFT
#define JEWELS_RIGHT  BUTTON_RIGHT
#define JEWELS_UP     BUTTON_SCROLL_BACK
#define JEWELS_DOWN   BUTTON_SCROLL_FWD
#define JEWELS_SELECT BUTTON_SELECT
#define JEWELS_CANCEL BUTTON_MENU
#define HK_SELECT "SELECT"
#define HK_CANCEL "MENU"

#elif CONFIG_KEYPAD == IAUDIO_X5M5_PAD
#define JEWELS_UP     BUTTON_UP
#define JEWELS_DOWN   BUTTON_DOWN
#define JEWELS_LEFT   BUTTON_LEFT
#define JEWELS_RIGHT  BUTTON_RIGHT
#define JEWELS_SELECT BUTTON_SELECT
#define JEWELS_CANCEL BUTTON_POWER
#define HK_SELECT "SELECT"
#define HK_CANCEL "POWER"

#elif CONFIG_KEYPAD == GIGABEAT_PAD
#define JEWELS_UP     BUTTON_UP
#define JEWELS_DOWN   BUTTON_DOWN
#define JEWELS_LEFT   BUTTON_LEFT
#define JEWELS_RIGHT  BUTTON_RIGHT
#define JEWELS_SELECT BUTTON_SELECT
#define JEWELS_CANCEL BUTTON_POWER
#define HK_SELECT "SELECT"
#define HK_CANCEL "POWER"


#elif CONFIG_KEYPAD == SONY_NWZ_PAD
#define JEWELS_UP      BUTTON_UP
#define JEWELS_DOWN    BUTTON_DOWN
#define JEWELS_LEFT    BUTTON_LEFT
#define JEWELS_RIGHT   BUTTON_RIGHT
#define JEWELS_SELECT  BUTTON_PLAY
#define JEWELS_CANCEL  BUTTON_BACK
#define HK_SELECT      "PLAY"
#define HK_CANCEL      "BACK"

#elif CONFIG_KEYPAD == CREATIVE_ZEN_PAD
#define JEWELS_UP      BUTTON_UP
#define JEWELS_DOWN    BUTTON_DOWN
#define JEWELS_LEFT    BUTTON_LEFT
#define JEWELS_RIGHT   BUTTON_RIGHT
#define JEWELS_SELECT  BUTTON_SELECT
#define JEWELS_CANCEL  BUTTON_BACK
#define HK_SELECT      "SELECT"
#define HK_CANCEL      "BACK"


#elif (CONFIG_KEYPAD == SANSA_E200_PAD) || \
      (CONFIG_KEYPAD == SANSA_CONNECT_PAD)
#define JEWELS_SCROLLWHEEL
#define JEWELS_UP     BUTTON_UP
#define JEWELS_DOWN   BUTTON_DOWN
#define JEWELS_LEFT   BUTTON_LEFT
#define JEWELS_RIGHT  BUTTON_RIGHT
#define JEWELS_PREV   BUTTON_SCROLL_BACK
#define JEWELS_NEXT   BUTTON_SCROLL_FWD
#define JEWELS_SELECT BUTTON_SELECT
#define JEWELS_CANCEL BUTTON_POWER
#define HK_SELECT "SELECT"
#define HK_CANCEL "POWER"

#elif (CONFIG_KEYPAD == SANSA_FUZE_PAD)
#define JEWELS_SCROLLWHEEL
#define JEWELS_UP     BUTTON_UP
#define JEWELS_DOWN   BUTTON_DOWN
#define JEWELS_LEFT   BUTTON_LEFT
#define JEWELS_RIGHT  BUTTON_RIGHT
#define JEWELS_PREV   BUTTON_SCROLL_BACK
#define JEWELS_NEXT   BUTTON_SCROLL_FWD
#define JEWELS_SELECT BUTTON_SELECT
#define JEWELS_CANCEL (BUTTON_HOME|BUTTON_REPEAT)
#define HK_SELECT "SELECT"
#define HK_CANCEL "HOME"

#elif CONFIG_KEYPAD == SANSA_C200_PAD || \
CONFIG_KEYPAD == SANSA_CLIP_PAD || \
CONFIG_KEYPAD == SANSA_M200_PAD
#define JEWELS_UP     BUTTON_UP
#define JEWELS_DOWN   BUTTON_DOWN
#define JEWELS_LEFT   BUTTON_LEFT
#define JEWELS_RIGHT  BUTTON_RIGHT
#define JEWELS_SELECT BUTTON_SELECT
#define JEWELS_CANCEL BUTTON_POWER
#define HK_SELECT "SELECT"
#define HK_CANCEL "POWER"

#elif CONFIG_KEYPAD == IRIVER_H10_PAD
#define JEWELS_UP     BUTTON_SCROLL_UP
#define JEWELS_DOWN   BUTTON_SCROLL_DOWN
#define JEWELS_LEFT   BUTTON_LEFT
#define JEWELS_RIGHT  BUTTON_RIGHT
#define JEWELS_SELECT BUTTON_PLAY
#define JEWELS_CANCEL BUTTON_POWER
#define HK_SELECT "PLAY"
#define HK_CANCEL "POWER"

#elif CONFIG_KEYPAD == GIGABEAT_S_PAD || \
      CONFIG_KEYPAD == SAMSUNG_YPR0_PAD
#define JEWELS_UP     BUTTON_UP
#define JEWELS_DOWN   BUTTON_DOWN
#define JEWELS_LEFT   BUTTON_LEFT
#define JEWELS_RIGHT  BUTTON_RIGHT
#define JEWELS_SELECT BUTTON_SELECT
#define JEWELS_CANCEL BUTTON_BACK
#define HK_SELECT "SELECT"
#define HK_CANCEL "BACK"

#elif CONFIG_KEYPAD == MROBE100_PAD
#define JEWELS_UP     BUTTON_UP
#define JEWELS_DOWN   BUTTON_DOWN
#define JEWELS_LEFT   BUTTON_LEFT
#define JEWELS_RIGHT  BUTTON_RIGHT
#define JEWELS_SELECT BUTTON_SELECT
#define JEWELS_CANCEL BUTTON_POWER
#define HK_SELECT "SELECT"
#define HK_CANCEL "POWER"

#elif CONFIG_KEYPAD == IAUDIO_M3_PAD
#define JEWELS_UP     BUTTON_RC_VOL_UP
#define JEWELS_DOWN   BUTTON_RC_VOL_DOWN
#define JEWELS_LEFT   BUTTON_RC_REW
#define JEWELS_RIGHT  BUTTON_RC_FF
#define JEWELS_SELECT BUTTON_RC_PLAY
#define JEWELS_CANCEL BUTTON_RC_REC
#define HK_SELECT "PLAY"
#define HK_CANCEL "REC"

#define JEWELS_RC_CANCEL BUTTON_REC

#elif CONFIG_KEYPAD == COWON_D2_PAD
#define JEWELS_CANCEL BUTTON_POWER
#define HK_CANCEL "POWER"

#elif CONFIG_KEYPAD == CREATIVE_ZENXFI3_PAD
#define JEWELS_UP     BUTTON_UP
#define JEWELS_DOWN   BUTTON_DOWN
#define JEWELS_LEFT   BUTTON_BACK
#define JEWELS_RIGHT  BUTTON_MENU
#define JEWELS_SELECT BUTTON_VOL_UP
#define JEWELS_CANCEL BUTTON_VOL_DOWN
#define HK_SELECT "VOL+"
#define HK_CANCEL "VOL-"

#elif CONFIG_KEYPAD == PHILIPS_HDD1630_PAD
#define JEWELS_UP     BUTTON_UP
#define JEWELS_DOWN   BUTTON_DOWN
#define JEWELS_LEFT   BUTTON_LEFT
#define JEWELS_RIGHT  BUTTON_RIGHT
#define JEWELS_SELECT BUTTON_SELECT
#define JEWELS_CANCEL BUTTON_POWER
#define HK_SELECT "SELECT"
#define HK_CANCEL "POWER"

#elif CONFIG_KEYPAD == PHILIPS_HDD6330_PAD
#define JEWELS_UP     BUTTON_UP
#define JEWELS_DOWN   BUTTON_DOWN
#define JEWELS_LEFT   BUTTON_LEFT
#define JEWELS_RIGHT  BUTTON_RIGHT
#define JEWELS_SELECT BUTTON_PLAY
#define JEWELS_CANCEL BUTTON_POWER
#define HK_SELECT "PLAY"
#define HK_CANCEL "POWER"

#elif CONFIG_KEYPAD == PHILIPS_SA9200_PAD
#define JEWELS_UP     BUTTON_UP
#define JEWELS_DOWN   BUTTON_DOWN
#define JEWELS_LEFT   BUTTON_PREV
#define JEWELS_RIGHT  BUTTON_NEXT
#define JEWELS_SELECT BUTTON_PLAY
#define JEWELS_CANCEL BUTTON_POWER
#define HK_SELECT "PLAY"
#define HK_CANCEL "POWER"

#elif CONFIG_KEYPAD == ONDAVX747_PAD || \
CONFIG_KEYPAD == ONDAVX777_PAD || \
CONFIG_KEYPAD == MROBE500_PAD
#define JEWELS_CANCEL BUTTON_POWER
#define HK_CANCEL "POWER"

#elif CONFIG_KEYPAD == TS28_PAD
#define JEWELS_CANCEL BUTTON_BACK
#define HK_CANCEL "BACK"

#elif (CONFIG_KEYPAD == SAMSUNG_YH820_PAD) || \
      (CONFIG_KEYPAD == SAMSUNG_YH92X_PAD)
#define JEWELS_UP     BUTTON_UP
#define JEWELS_DOWN   BUTTON_DOWN
#define JEWELS_LEFT   BUTTON_LEFT
#define JEWELS_RIGHT  BUTTON_RIGHT
#define JEWELS_SELECT BUTTON_PLAY
#define JEWELS_CANCEL BUTTON_REW
#define HK_SELECT "PLAY"
#define HK_CANCEL "REWIND"

#elif CONFIG_KEYPAD == PBELL_VIBE500_PAD
#define JEWELS_UP     BUTTON_UP
#define JEWELS_DOWN   BUTTON_DOWN
#define JEWELS_LEFT   BUTTON_PREV
#define JEWELS_RIGHT  BUTTON_NEXT
#define JEWELS_SELECT BUTTON_OK
#define JEWELS_CANCEL BUTTON_REC
#define HK_SELECT "OK"
#define HK_CANCEL "REC"

#elif CONFIG_KEYPAD == MPIO_HD200_PAD
#define JEWELS_LEFT   BUTTON_VOL_DOWN
#define JEWELS_RIGHT  BUTTON_VOL_UP
#define JEWELS_UP     BUTTON_REW
#define JEWELS_DOWN   BUTTON_FF
#define JEWELS_SELECT BUTTON_FUNC
#define JEWELS_CANCEL BUTTON_REC
#define HK_SELECT "FUNC"
#define HK_CANCEL "REC"

#elif CONFIG_KEYPAD == MPIO_HD300_PAD
#define JEWELS_LEFT   BUTTON_REW
#define JEWELS_RIGHT  BUTTON_FF
#define JEWELS_UP     BUTTON_UP
#define JEWELS_DOWN   BUTTON_DOWN
#define JEWELS_SELECT BUTTON_ENTER
#define JEWELS_CANCEL BUTTON_MENU
#define HK_SELECT "ENTER"
#define HK_CANCEL "MENU"

#elif CONFIG_KEYPAD == SANSA_FUZEPLUS_PAD
#define JEWELS_LEFT   BUTTON_LEFT
#define JEWELS_RIGHT  BUTTON_RIGHT
#define JEWELS_UP     BUTTON_UP
#define JEWELS_DOWN   BUTTON_DOWN
#define JEWELS_SELECT BUTTON_SELECT
#define JEWELS_CANCEL BUTTON_POWER
#define HK_SELECT "SELECT"
#define HK_CANCEL "POWER"

#elif CONFIG_KEYPAD == AGPTEK_ROCKER_PAD
#define JEWELS_LEFT   BUTTON_LEFT
#define JEWELS_RIGHT  BUTTON_RIGHT
#define JEWELS_UP     BUTTON_UP
#define JEWELS_DOWN   BUTTON_DOWN
#define JEWELS_SELECT BUTTON_SELECT
#define JEWELS_CANCEL BUTTON_POWER
#define HK_SELECT "SELECT"
#define HK_CANCEL "POWER"

#elif (CONFIG_KEYPAD == HM60X_PAD) || \
    (CONFIG_KEYPAD == HM801_PAD)
#define JEWELS_LEFT   BUTTON_LEFT
#define JEWELS_RIGHT  BUTTON_RIGHT
#define JEWELS_UP     BUTTON_UP
#define JEWELS_DOWN   BUTTON_DOWN
#define JEWELS_SELECT BUTTON_SELECT
#define JEWELS_CANCEL BUTTON_POWER
#define HK_SELECT "SELECT"
#define HK_CANCEL "POWER"

#elif CONFIG_KEYPAD == DX50_PAD
#define JEWELS_CANCEL BUTTON_POWER
#define HK_CANCEL "Power"

#elif CONFIG_KEYPAD == CREATIVE_ZENXFI2_PAD
#define JEWELS_CANCEL BUTTON_POWER
#define HK_CANCEL "Power"

#elif CONFIG_KEYPAD == XDUOO_X3_PAD || CONFIG_KEYPAD == XDUOO_X3II_PAD || CONFIG_KEYPAD == XDUOO_X20_PAD
#define JEWELS_UP     BUTTON_HOME
#define JEWELS_DOWN   BUTTON_OPTION
#define JEWELS_LEFT   BUTTON_PREV
#define JEWELS_RIGHT  BUTTON_NEXT
#define JEWELS_SELECT BUTTON_PLAY
#define JEWELS_CANCEL BUTTON_POWER
#define HK_SELECT "PLAY"
#define HK_CANCEL "POWER"

#elif CONFIG_KEYPAD == IHIFI_770_PAD || CONFIG_KEYPAD == IHIFI_800_PAD
#define JEWELS_UP     BUTTON_PREV
#define JEWELS_DOWN   BUTTON_NEXT
#define JEWELS_LEFT   BUTTON_HOME
#define JEWELS_RIGHT  BUTTON_VOL_DOWN
#define JEWELS_SELECT BUTTON_PLAY
#define JEWELS_CANCEL BUTTON_POWER
#define HK_SELECT "PLAY"
#define HK_CANCEL "POWER"

#elif CONFIG_KEYPAD == EROSQ_PAD
#define JEWELS_UP     BUTTON_PREV
#define JEWELS_DOWN   BUTTON_NEXT
#define JEWELS_LEFT   BUTTON_SCROLL_BACK
#define JEWELS_RIGHT  BUTTON_SCROLL_FWD
#define JEWELS_SELECT BUTTON_PLAY
#define JEWELS_CANCEL BUTTON_BACK
#define HK_SELECT "PLAY"
#define HK_CANCEL "BACK"

#elif CONFIG_KEYPAD == FIIO_M3K_PAD
#define JEWELS_UP       BUTTON_UP
#define JEWELS_DOWN     BUTTON_DOWN
#define JEWELS_LEFT     BUTTON_LEFT
#define JEWELS_RIGHT    BUTTON_RIGHT
#define JEWELS_SELECT   BUTTON_SELECT
#define JEWELS_CANCEL   BUTTON_BACK
#define HK_SELECT "SELECT"
#define HK_CANCEL "BACK"

#elif CONFIG_KEYPAD == SHANLING_Q1_PAD || CONFIG_KEYPAD == HIBY_R3PROII_PAD || CONFIG_KEYPAD == HIDIZS_AP80MAX_PAD
/* use touchscreen */

#elif CONFIG_KEYPAD == MA_PAD
#define JEWELS_UP       BUTTON_UP
#define JEWELS_DOWN     BUTTON_DOWN
#define JEWELS_LEFT     BUTTON_LEFT
#define JEWELS_RIGHT    BUTTON_RIGHT
#define JEWELS_SELECT   BUTTON_PLAY
#define JEWELS_CANCEL   BUTTON_BACK
#define HK_SELECT "PLAY"
#define HK_CANCEL "BACK"

#elif CONFIG_KEYPAD == RG_NANO_PAD
#define JEWELS_UP     BUTTON_UP
#define JEWELS_DOWN   BUTTON_DOWN
#define JEWELS_LEFT   BUTTON_LEFT
#define JEWELS_RIGHT  BUTTON_RIGHT
#define JEWELS_SELECT BUTTON_A
#define JEWELS_CANCEL BUTTON_START
#define HK_SELECT "A"
#define HK_CANCEL "START"

#elif CONFIG_KEYPAD == N3DS_PAD
#define JEWELS_UP     BUTTON_UP
#define JEWELS_DOWN   BUTTON_DOWN
#define JEWELS_LEFT   BUTTON_LEFT
#define JEWELS_RIGHT  BUTTON_RIGHT
#define JEWELS_SELECT BUTTON_SELECT
#define JEWELS_CANCEL BUTTON_BACK
#define HK_SELECT "A"
#define HK_CANCEL "B"

#elif CONFIG_KEYPAD == ECHO_R1_PAD
#define JEWELS_UP     BUTTON_UP
#define JEWELS_DOWN   BUTTON_DOWN
#define JEWELS_LEFT   BUTTON_LEFT
#define JEWELS_RIGHT  BUTTON_RIGHT
#define JEWELS_SELECT BUTTON_A
#define JEWELS_CANCEL BUTTON_POWER
#define HK_SELECT "A"
#define HK_CANCEL "POWER"

#elif CONFIG_KEYPAD == YP3_PAD
#define JEWELS_UP       BUTTON_UP
#define JEWELS_DOWN     BUTTON_DOWN
#define JEWELS_LEFT     BUTTON_LEFT
#define JEWELS_RIGHT    BUTTON_RIGHT
#define JEWELS_SELECT   (BUTTON_SELECT | BUTTON_REL)
#define JEWELS_CANCEL   (BUTTON_SELECT | BUTTON_REPEAT)
#ifdef HAVE_GAME_KEYS
#define HK_SELECT       "MENU"
#define HK_CANCEL       "Hold CENTER"
#else
#define HK_SELECT       "SELECT release"
#define HK_CANCEL       "Long SELECT"
#endif

#elif CONFIG_KEYPAD == PSP_PAD
#define JEWELS_UP     BUTTON_UP
#define JEWELS_DOWN   BUTTON_DOWN
#define JEWELS_LEFT   BUTTON_LEFT
#define JEWELS_RIGHT  BUTTON_RIGHT
#define JEWELS_SELECT BUTTON_SELECT
#define JEWELS_CANCEL BUTTON_BACK
#define HK_SELECT "Cross"
#define HK_CANCEL "Circle"

#else
#error No keymap defined!
#endif

#ifdef HAVE_TOUCHSCREEN
#ifndef JEWELS_UP
#define JEWELS_UP     BUTTON_TOPMIDDLE
#endif
#ifndef JEWELS_DOWN
#define JEWELS_DOWN   BUTTON_BOTTOMMIDDLE
#endif
#ifndef JEWELS_LEFT
#define JEWELS_LEFT   BUTTON_MIDLEFT
#endif
#ifndef JEWELS_RIGHT
#define JEWELS_RIGHT  BUTTON_MIDRIGHT
#endif
#ifndef JEWELS_SELECT
#define JEWELS_SELECT BUTTON_CENTER
#define HK_SELECT "CENTER"
#endif
#ifndef JEWELS_CANCEL
#define JEWELS_CANCEL BUTTON_TOPLEFT
#define HK_CANCEL "TOPLEFT"
#endif
#endif

#define TILE_WIDTH  BMPWIDTH_jewels
#define TILE_HEIGHT (BMPHEIGHT_jewels/23)

#if LCD_HEIGHT < LCD_WIDTH
/* This calculation assumes integer division w/ LCD_HEIGHT/TILE_HEIGHT */
#define YOFS        LCD_HEIGHT-((LCD_HEIGHT/TILE_HEIGHT)*TILE_HEIGHT)
#else
#define YOFS        0
#endif
#endif /* !NATIVE_TOUCH */

#define NUM_SCORES  5

/* swap directions */
#define SWAP_UP    0
#define SWAP_RIGHT 1
#define SWAP_DOWN  2
#define SWAP_LEFT  3

/* play board dimension */
#define BJ_HEIGHT 9
#define BJ_WIDTH  8

/* next level threshold */
#define LEVEL_PTS 100

#ifndef NATIVE_TOUCH
/* animation frame rate */
#define MAX_FPS 20

/* text margin */
#define MARGIN 5
#endif

/* Game types */
enum game_type {
    GAME_TYPE_NORMAL,
    GAME_TYPE_PUZZLE
};

#ifndef NATIVE_TOUCH
/* external bitmaps */
extern const fb_data jewels[];

/* tile background colors */
#ifdef HAVE_LCD_COLOR
static const unsigned jewels_bkgd[2] = {
    LCD_RGBPACK(104, 63, 63),
    LCD_RGBPACK(83, 44, 44)
};
#endif
#endif /* !NATIVE_TOUCH */

/* the tile struct
 * type is the jewel number 0-7
 * falling if the jewel is falling
 * delete marks the jewel for deletion
 */
struct tile {
    int type;
    bool falling;
    bool delete;
};

/* the game context struct
 * score is the current level score
 * segments is the number of cleared segments in the current run
 * level is the current level
 * tmp_type is the select type in the menu
 * type is the game type (normal or puzzle)
 * playboard is the game playing board (first row is hidden)
 * num_jewels is the number of different jewels to use
 */
struct game_context {
    unsigned int score;
    unsigned int segments;
    unsigned int level;
    unsigned int type;
    unsigned int tmp_type;
    struct tile playboard[BJ_HEIGHT][BJ_WIDTH];
    unsigned int num_jewels;
};

#define MAX_NUM_JEWELS 7

#define MAX_PUZZLE_TILES 4
#define NUM_PUZZLE_LEVELS 10

struct puzzle_tile {
    int x;
    int y;
    int tile_type;
};

struct puzzle_level {
    unsigned int num_jewels;
    unsigned int num_tiles;
    struct puzzle_tile tiles[MAX_PUZZLE_TILES];
};

#define PUZZLE_TILE_UP      1
#define PUZZLE_TILE_DOWN    2
#define PUZZLE_TILE_LEFT    4
#define PUZZLE_TILE_RIGHT   8

struct puzzle_level puzzle_levels[NUM_PUZZLE_LEVELS] = {
    { 5, 2, { {3, 3, PUZZLE_TILE_RIGHT},
              {4, 2, PUZZLE_TILE_LEFT} } },
    { 5, 2, { {3, 2, PUZZLE_TILE_DOWN},
              {3, 4, PUZZLE_TILE_UP} } },
    { 6, 3, { {3, 2, PUZZLE_TILE_DOWN},
              {3, 4, PUZZLE_TILE_UP|PUZZLE_TILE_DOWN},
              {3, 6, PUZZLE_TILE_UP} } },
    { 6, 3, { {3, 2, PUZZLE_TILE_RIGHT},
              {4, 3, PUZZLE_TILE_LEFT|PUZZLE_TILE_RIGHT},
              {5, 4, PUZZLE_TILE_LEFT} } },
    { 6, 2, { {3, 4, PUZZLE_TILE_RIGHT},
              {4, 2, PUZZLE_TILE_LEFT} } },
    { 6, 2, { {3, 2, PUZZLE_TILE_DOWN},
              {4, 4, PUZZLE_TILE_UP} } },
    { 7, 4, { {3, 2, PUZZLE_TILE_RIGHT|PUZZLE_TILE_DOWN},
              {4, 3, PUZZLE_TILE_LEFT|PUZZLE_TILE_DOWN},
              {3, 4, PUZZLE_TILE_RIGHT|PUZZLE_TILE_UP},
              {4, 4, PUZZLE_TILE_LEFT|PUZZLE_TILE_UP} } },
    { 6, 3, { {3, 2, PUZZLE_TILE_DOWN},
              {4, 4, PUZZLE_TILE_UP|PUZZLE_TILE_DOWN},
              {3, 6, PUZZLE_TILE_UP} } },
    { 7, 3, { {2, 2, PUZZLE_TILE_RIGHT},
              {4, 1, PUZZLE_TILE_LEFT|PUZZLE_TILE_RIGHT},
              {5, 4, PUZZLE_TILE_LEFT} } },
    { 7, 4, { {3, 0, PUZZLE_TILE_RIGHT|PUZZLE_TILE_DOWN},
              {5, 0, PUZZLE_TILE_LEFT|PUZZLE_TILE_DOWN},
              {2, 7, PUZZLE_TILE_RIGHT|PUZZLE_TILE_UP},
              {4, 7, PUZZLE_TILE_LEFT|PUZZLE_TILE_UP} } },
};

#define SAVE_FILE  PLUGIN_GAMES_DATA_DIR "/jewels.save"
#define SCORE_FILE PLUGIN_GAMES_DATA_DIR "/jewels.score"
struct highscore highscores[NUM_SCORES];

#ifndef NATIVE_TOUCH
static bool resume_file = false;

/*****************************************************************************
* jewels_setcolors() set the foreground and background colors.
******************************************************************************/
static inline void jewels_setcolors(void) {
#ifdef HAVE_LCD_COLOR
    rb->lcd_set_background(LCD_RGBPACK(49, 26, 26));
    rb->lcd_set_foreground(LCD_RGBPACK(210, 181, 181));
#endif
}
#endif

/*****************************************************************************
* jewels_isvalid() checks what a file on the card said.
******************************************************************************/
static bool jewels_isvalid(const struct game_context* bj)
{
    unsigned int levels = bj->type == GAME_TYPE_PUZZLE ? NUM_PUZZLE_LEVELS
                                                       : INT_MAX / LEVEL_PTS;

    for(int i=0; i<BJ_HEIGHT; i++) {
        for(int j=0; j<BJ_WIDTH; j++) {
            int type = bj->playboard[i][j].type;
            if(type < 0 || type > MAX_NUM_JEWELS+15) return false;
        }
    }
    return bj->type <= GAME_TYPE_PUZZLE && bj->tmp_type <= GAME_TYPE_PUZZLE &&
           bj->num_jewels >= 1 && bj->num_jewels <= MAX_NUM_JEWELS &&
           bj->level >= 1 && bj->level <= levels;
}

/*****************************************************************************
* jewels_loadgame() loads the saved game and returns load success.
******************************************************************************/
static bool jewels_loadgame(struct game_context* bj)
{
    int fd;
    bool loaded = false;

    /* open game file */
    fd = rb->open(SAVE_FILE, O_RDONLY);
    if(fd < 0) return loaded;

    /* read in saved game */
    while(true) {
        if(rb->read(fd, &bj->tmp_type, sizeof(bj->tmp_type)) <= 0) break;
        if(rb->read(fd, &bj->type, sizeof(bj->type)) <= 0) break;
        if(rb->read(fd, &bj->score, sizeof(bj->score)) <= 0) break;
        if(rb->read(fd, &bj->level, sizeof(bj->level)) <= 0) break;
        if(rb->read(fd, &bj->segments, sizeof(bj->segments)) <= 0) break;
        if(rb->read(fd, &bj->num_jewels, sizeof(bj->num_jewels)) <= 0) break;
        if(rb->read(fd, bj->playboard, sizeof(bj->playboard)) <
           (ssize_t)sizeof(bj->playboard)) break;
        loaded = jewels_isvalid(bj);
        break;
    }

    rb->close(fd);

    return loaded;
}

/*****************************************************************************
* jewels_savegame() saves the current game state.
******************************************************************************/
static void jewels_savegame(struct game_context* bj)
{
    int fd;
    /* write out the game state to the save file */
    fd = rb->open(SAVE_FILE, O_WRONLY|O_CREAT, 0666);
    if(fd < 0) return;

    rb->write(fd, &bj->tmp_type, sizeof(bj->tmp_type));
    rb->write(fd, &bj->type, sizeof(bj->type));
    rb->write(fd, &bj->score, sizeof(bj->score));
    rb->write(fd, &bj->level, sizeof(bj->level));
    rb->write(fd, &bj->segments, sizeof(bj->segments));
    rb->write(fd, &bj->num_jewels, sizeof(bj->num_jewels));
    rb->write(fd, bj->playboard, sizeof(bj->playboard));
    rb->close(fd);
}

#ifdef NATIVE_TOUCH
/* The board is drawn, and its moves animated, by the game's screen (below) */
static void jewels_drawboard(struct game_context* bj) {
    (void)bj;
    ui_redraw();
}

static void jewels_animatefall(struct game_context* bj) {
    (void)bj;
}

static void jewels_showlevel(struct game_context* bj) {
    char text[32];

    rb->snprintf(text, sizeof(text), ui_tr(JEWELS_LEVEL), bj->level);
    ui_toast(text);
}
#else
static void jewels_showlevel(struct game_context* bj) {
    rb->splashf(HZ*2, "Level %d", bj->level);
}

/*****************************************************************************
* jewels_drawboard() redraws the entire game board.
******************************************************************************/
static void jewels_drawboard(struct game_context* bj) {
    int i, j;
    int w, h;
    unsigned int tempscore;
    unsigned int size;
    char *title = "Level";
    char str[10];

    if (bj->type == GAME_TYPE_NORMAL) {
        tempscore = (bj->score>LEVEL_PTS ? LEVEL_PTS : bj->score);
        size = LEVEL_PTS;
    } else {
        tempscore = (bj->level>NUM_PUZZLE_LEVELS ? NUM_PUZZLE_LEVELS : bj->level);
        size = NUM_PUZZLE_LEVELS;
    }

    /* clear screen */
    rb->lcd_clear_display();

    /* dispay playing board */
    for(i=0; i<BJ_HEIGHT-1; i++){
        for(j=0; j<BJ_WIDTH; j++){
#ifdef HAVE_LCD_COLOR
            rb->lcd_set_foreground(jewels_bkgd[(i+j)%2]);
            rb->lcd_fillrect(j*TILE_WIDTH, i*TILE_HEIGHT+YOFS,
                                TILE_WIDTH, TILE_HEIGHT);
            rb->lcd_bitmap_transparent_part(jewels,
                           0, TILE_HEIGHT*(bj->playboard[i+1][j].type),
                           STRIDE(  SCREEN_MAIN,
                                    BMPWIDTH_jewels, BMPHEIGHT_jewels),
                           j*TILE_WIDTH, i*TILE_HEIGHT+YOFS,
                           TILE_WIDTH, TILE_HEIGHT);
#else
            rb->lcd_bitmap_part(jewels,
                           0, TILE_HEIGHT*(bj->playboard[i+1][j].type),
                           STRIDE(  SCREEN_MAIN,
                                    BMPWIDTH_jewels, BMPHEIGHT_jewels),
                           j*TILE_WIDTH, i*TILE_HEIGHT+YOFS,
                           TILE_WIDTH, TILE_HEIGHT);
#endif
        }
    }

#if LCD_WIDTH > LCD_HEIGHT /* horizontal layout */

    /* draw separator lines */
    jewels_setcolors();
    rb->lcd_vline(BJ_WIDTH*TILE_WIDTH, 0, LCD_HEIGHT-1);

    rb->lcd_hline(BJ_WIDTH*TILE_WIDTH, LCD_WIDTH-1, 18);
    rb->lcd_hline(BJ_WIDTH*TILE_WIDTH, LCD_WIDTH-1, LCD_HEIGHT-10);

    /* draw progress bar */
#ifdef HAVE_LCD_COLOR
    rb->lcd_set_foreground(LCD_RGBPACK(104, 63, 63));
#endif
    rb->lcd_fillrect(BJ_WIDTH*TILE_WIDTH+(LCD_WIDTH-BJ_WIDTH*TILE_WIDTH)/4,
                     (LCD_HEIGHT-10)-(((LCD_HEIGHT-10)-18)*
                         tempscore/size),
                     (LCD_WIDTH-BJ_WIDTH*TILE_WIDTH)/2,
                     ((LCD_HEIGHT-10)-18)*tempscore/size);
#ifdef HAVE_LCD_COLOR
    rb->lcd_set_foreground(LCD_RGBPACK(83, 44, 44));
    rb->lcd_drawrect(BJ_WIDTH*TILE_WIDTH+(LCD_WIDTH-BJ_WIDTH*TILE_WIDTH)/4+1,
                     (LCD_HEIGHT-10)-(((LCD_HEIGHT-10)-18)*
                         tempscore/size)+1,
                     (LCD_WIDTH-BJ_WIDTH*TILE_WIDTH)/2-2,
                     ((LCD_HEIGHT-10)-18)*tempscore/size-1);
    jewels_setcolors();
    rb->lcd_drawrect(BJ_WIDTH*TILE_WIDTH+(LCD_WIDTH-BJ_WIDTH*TILE_WIDTH)/4,
                     (LCD_HEIGHT-10)-(((LCD_HEIGHT-10)-18)*tempscore/size),
                     (LCD_WIDTH-BJ_WIDTH*TILE_WIDTH)/2,
                     ((LCD_HEIGHT-10)-18)*tempscore/size+1);
#endif

    /* print text */
    rb->lcd_getstringsize(title, &w, &h);
    rb->lcd_putsxy(LCD_WIDTH-(LCD_WIDTH-BJ_WIDTH*TILE_WIDTH)/2-w/2, 1, title);
    rb->snprintf(str, 4, "%d", bj->level);
    rb->lcd_getstringsize(str, &w, &h);
    rb->lcd_putsxy(LCD_WIDTH-(LCD_WIDTH-BJ_WIDTH*TILE_WIDTH)/2-w/2, 10, str);

    if (bj->type == GAME_TYPE_NORMAL) {
        rb->snprintf(str, 6, "%d", (bj->level-1)*LEVEL_PTS+bj->score);
        rb->lcd_getstringsize(str, &w, &h);
        rb->lcd_putsxy(LCD_WIDTH-(LCD_WIDTH-BJ_WIDTH*TILE_WIDTH)/2-w/2,
                       LCD_HEIGHT-8, str);
    }

#elif LCD_WIDTH < LCD_HEIGHT /* vertical layout */

    /* draw separator lines */
    jewels_setcolors();
    rb->lcd_hline(0, LCD_WIDTH-1, 8*TILE_HEIGHT+YOFS);
    rb->lcd_hline(0, LCD_WIDTH-1, LCD_HEIGHT-14);
    rb->lcd_vline(LCD_WIDTH/2, LCD_HEIGHT-14, LCD_HEIGHT-1);

    /* draw progress bar */
#ifdef HAVE_LCD_COLOR
    rb->lcd_set_foreground(LCD_RGBPACK(104, 63, 63));
#endif
    rb->lcd_fillrect(0, (8*TILE_HEIGHT+YOFS)
                    +(LCD_HEIGHT-14-(8*TILE_HEIGHT+YOFS))/4,
                     LCD_WIDTH*tempscore/size,
                     (LCD_HEIGHT-14-(8*TILE_HEIGHT+YOFS))/2);
#ifdef HAVE_LCD_COLOR
    rb->lcd_set_foreground(LCD_RGBPACK(83, 44, 44));
    rb->lcd_drawrect(1, (8*TILE_HEIGHT+YOFS)
                    +(LCD_HEIGHT-14-(8*TILE_HEIGHT+YOFS))/4+1,
                     LCD_WIDTH*tempscore/size-1,
                     (LCD_HEIGHT-14-(8*TILE_HEIGHT+YOFS))/2-2);
    jewels_setcolors();
    rb->lcd_drawrect(0, (8*TILE_HEIGHT+YOFS)
                    +(LCD_HEIGHT-14-(8*TILE_HEIGHT+YOFS))/4,
                     LCD_WIDTH*tempscore/size+1,
                     (LCD_HEIGHT-14-(8*TILE_HEIGHT+YOFS))/2);
#endif

    /* print text */
    rb->lcd_putsxyf(1, LCD_HEIGHT-10, "%s %d", title, bj->level);

    if (bj->type == GAME_TYPE_NORMAL) {
        rb->snprintf(str, 6, "%d", (bj->level-1)*LEVEL_PTS+bj->score);
        rb->lcd_getstringsize(str, &w, &h);
        rb->lcd_putsxy((LCD_WIDTH-2)-w, LCD_HEIGHT-10, str);
    }


#else /* square layout */

    /* draw separator lines */
    jewels_setcolors();
    rb->lcd_hline(0, LCD_WIDTH-1, 8*TILE_HEIGHT+YOFS);
    rb->lcd_vline(BJ_WIDTH*TILE_WIDTH, 0, 8*TILE_HEIGHT+YOFS);
    rb->lcd_vline(LCD_WIDTH/2, 8*TILE_HEIGHT+YOFS, LCD_HEIGHT-1);

    /* draw progress bar */
#ifdef HAVE_LCD_COLOR
    rb->lcd_set_foreground(LCD_RGBPACK(104, 63, 63));
#endif
    rb->lcd_fillrect(BJ_WIDTH*TILE_WIDTH+(LCD_WIDTH-BJ_WIDTH*TILE_WIDTH)/4,
                     (8*TILE_HEIGHT+YOFS)-(8*TILE_HEIGHT+YOFS)*tempscore/size,
                     (LCD_WIDTH-BJ_WIDTH*TILE_WIDTH)/2,
                     (8*TILE_HEIGHT+YOFS)*tempscore/size);
#ifdef HAVE_LCD_COLOR
    rb->lcd_set_foreground(LCD_RGBPACK(83, 44, 44));
    rb->lcd_drawrect(BJ_WIDTH*TILE_WIDTH+(LCD_WIDTH-BJ_WIDTH*TILE_WIDTH)/4+1,
                     (8*TILE_HEIGHT+YOFS)-(8*TILE_HEIGHT+YOFS)
                        *tempscore/size+1,
                     (LCD_WIDTH-BJ_WIDTH*TILE_WIDTH)/2-2,
                     (8*TILE_HEIGHT+YOFS)*tempscore/size-1);
    jewels_setcolors();
    rb->lcd_drawrect(BJ_WIDTH*TILE_WIDTH+(LCD_WIDTH-BJ_WIDTH*TILE_WIDTH)/4,
                     (8*TILE_HEIGHT+YOFS)-(8*TILE_HEIGHT+YOFS)
                        *tempscore/size,
                     (LCD_WIDTH-BJ_WIDTH*TILE_WIDTH)/2,
                     (8*TILE_HEIGHT+YOFS)*tempscore/size+1);
#endif

    /* print text */
    rb->lcd_putsxyf(1, LCD_HEIGHT-(LCD_HEIGHT-(8*TILE_HEIGHT+YOFS))/2-3,"%s %d",
                   title, bj->level);

    if (bj->type == GAME_TYPE_NORMAL) {
        rb->snprintf(str, 6, "%d", (bj->level-1)*LEVEL_PTS+bj->score);
        rb->lcd_getstringsize(str, &w, &h);
        rb->lcd_putsxy((LCD_WIDTH-2)-w,
                       LCD_HEIGHT-(LCD_HEIGHT-(8*TILE_HEIGHT+YOFS))/2-3, str);
    }

#endif /* layout */

    rb->lcd_update();
}

/*****************************************************************************
* jewels_animatefall() moves the marked jewels one row down on the screen.
******************************************************************************/
static void jewels_animatefall(struct game_context* bj) {
    int i, j, k;
    long lasttick, currenttick;

    /* animate falling jewels */
    lasttick = *rb->current_tick;

    for(k=1; k<=8; k++) {
        for(i=BJ_HEIGHT-2; i>=0; i--) {
            for(j=0; j<BJ_WIDTH; j++) {
                if(bj->playboard[i][j].falling &&
                   bj->playboard[i][j].type != 0) {
                    /* clear old position */
#ifdef HAVE_LCD_COLOR
                    if(i == 0 && YOFS) {
                        rb->lcd_set_foreground(rb->lcd_get_background());
                    } else {
                        rb->lcd_set_foreground(jewels_bkgd[(i-1+j)%2]);
                    }
                    rb->lcd_fillrect(j*TILE_WIDTH, (i-1)*TILE_HEIGHT+YOFS,
                                        TILE_WIDTH, TILE_HEIGHT);
                    if(bj->playboard[i+1][j].type == 0) {
                        rb->lcd_set_foreground(jewels_bkgd[(i+j)%2]);
                        rb->lcd_fillrect(j*TILE_WIDTH, i*TILE_HEIGHT+YOFS,
                                        TILE_WIDTH, TILE_HEIGHT);
                    }
#else
                    rb->lcd_set_drawmode(DRMODE_SOLID|DRMODE_INVERSEVID);
                    rb->lcd_fillrect(j*TILE_WIDTH, (i-1)*TILE_HEIGHT+YOFS,
                                        TILE_WIDTH, TILE_HEIGHT);
                    if(bj->playboard[i+1][j].type == 0) {
                        rb->lcd_fillrect(j*TILE_WIDTH, i*TILE_HEIGHT+YOFS,
                                        TILE_WIDTH, TILE_HEIGHT);
                    }
                    rb->lcd_set_drawmode(DRMODE_SOLID);
#endif

                    /* draw new position */
#ifdef HAVE_LCD_COLOR
                    rb->lcd_bitmap_transparent_part(jewels, 0,
                                   TILE_HEIGHT*(bj->playboard[i][j].type),
                                   STRIDE(  SCREEN_MAIN,
                                            BMPWIDTH_jewels,
                                            BMPHEIGHT_jewels),
                                   j*TILE_WIDTH,
                                   (i-1)*TILE_HEIGHT+YOFS+
                                       ((((TILE_HEIGHT<<10)*k)/8)>>10),
                                   TILE_WIDTH, TILE_HEIGHT);
#else
                    rb->lcd_bitmap_part(jewels, 0,
                                   TILE_HEIGHT*(bj->playboard[i][j].type),
                                   STRIDE(  SCREEN_MAIN,
                                            BMPWIDTH_jewels,
                                            BMPHEIGHT_jewels),
                                   j*TILE_WIDTH,
                                   (i-1)*TILE_HEIGHT+YOFS+
                                       ((((TILE_HEIGHT<<10)*k)/8)>>10),
                                   TILE_WIDTH, TILE_HEIGHT);
#endif
                }
            }
        }

        rb->lcd_update_rect(0, 0, TILE_WIDTH*8, LCD_HEIGHT);
        jewels_setcolors();

        /* framerate limiting */
        currenttick = *rb->current_tick;
        if(currenttick-lasttick < HZ/MAX_FPS) {
            rb->sleep((HZ/MAX_FPS)-(currenttick-lasttick));
        } else {
            rb->yield();
        }
        lasttick = currenttick;
    }
}
#endif /* !NATIVE_TOUCH */

/*****************************************************************************
* jewels_markfalling() marks the jewels with an empty spot below them and adds
* new random jewels in the hidden top row; false if none has to fall.
******************************************************************************/
static bool jewels_markfalling(struct game_context* bj) {
    int i, j;
    bool mark, any = false;

    for(j=0; j<BJ_WIDTH; j++) {
        mark = false;
        if(bj->playboard[1][j].type == 0) {
            bj->playboard[0][j].type = rb->rand()%bj->num_jewels+1;
        }
        for(i=BJ_HEIGHT-2; i>=0; i--) {
            if(bj->playboard[i+1][j].type == 0) mark = true;
            if(mark) bj->playboard[i][j].falling = any = true;
        }
    }

    return any;
}

/*****************************************************************************
* jewels_dropfalling() moves the marked jewels one row down on the board.
******************************************************************************/
static void jewels_dropfalling(struct game_context* bj) {
    int i, j;

    /* shift jewels down */
    for(j=0; j<BJ_WIDTH; j++) {
        for(i=BJ_HEIGHT-1; i>=1; i--) {
            if(bj->playboard[i-1][j].falling) {
                bj->playboard[i][j].type = bj->playboard[i-1][j].type;
            }
        }
    }

    /* clear out top row */
    for(j=0; j<BJ_WIDTH; j++) {
        bj->playboard[0][j].type = 0;
    }

    /* mark everything not falling */
    for(i=0; i<BJ_HEIGHT; i++) {
        for(j=0; j<BJ_WIDTH; j++) {
            bj->playboard[i][j].falling = false;
        }
    }
}

/*****************************************************************************
* jewels_putjewels() makes the jewels fall to fill empty spots and adds
* new random jewels at the empty spots at the top of each row.
******************************************************************************/
static void jewels_putjewels(struct game_context* bj){
    while(jewels_markfalling(bj)) {
        jewels_animatefall(bj);
        jewels_dropfalling(bj);
    }
}

/*****************************************************************************
* jewels_clearjewels() finds all the connected rows and columns and
*     calculates and returns the points earned.
******************************************************************************/
static unsigned int jewels_clearjewels(struct game_context* bj) {
    int i, j;
    int last, run;
    unsigned int points = 0;

    /* check for connected rows */
    for(i=1; i<BJ_HEIGHT; i++) {
        last = 0;
        run = 1;
        for(j=0; j<BJ_WIDTH; j++) {
            if(bj->playboard[i][j].type == last &&
               bj->playboard[i][j].type != 0 &&
               bj->playboard[i][j].type <= MAX_NUM_JEWELS) {
                run++;

                if(run == 3) {
                    bj->segments++;
                    points += bj->segments;
                    bj->playboard[i][j].delete = true;
                    bj->playboard[i][j-1].delete = true;
                    bj->playboard[i][j-2].delete = true;
                } else if(run > 3) {
                    points++;
                    bj->playboard[i][j].delete = true;
                }
            } else {
                run = 1;
                last = bj->playboard[i][j].type;
            }
        }
    }

    /* check for connected columns */
    for(j=0; j<BJ_WIDTH; j++) {
        last = 0;
        run = 1;
        for(i=1; i<BJ_HEIGHT; i++) {
            if(bj->playboard[i][j].type != 0 &&
               bj->playboard[i][j].type == last &&
               bj->playboard[i][j].type <= MAX_NUM_JEWELS) {
                run++;

                if(run == 3) {
                    bj->segments++;
                    points += bj->segments;
                    bj->playboard[i][j].delete = true;
                    bj->playboard[i-1][j].delete = true;
                    bj->playboard[i-2][j].delete = true;
                } else if(run > 3) {
                    points++;
                    bj->playboard[i][j].delete = true;
                }
            } else {
                run = 1;
                last = bj->playboard[i][j].type;
            }
        }
    }

    /* clear deleted jewels */
    for(i=1; i<BJ_HEIGHT; i++) {
        for(j=0; j<BJ_WIDTH; j++) {
            if(bj->playboard[i][j].delete) {
                bj->playboard[i][j].delete = false;
                bj->playboard[i][j].type = 0;
            }
        }
    }

    return points;
}

/*****************************************************************************
* jewels_runboard() runs the board until it settles in a fixed state and
*     returns points earned.
******************************************************************************/
static unsigned int jewels_runboard(struct game_context* bj) {
    unsigned int points = 0;
    unsigned int ret;

    bj->segments = 0;

    while((ret = jewels_clearjewels(bj)) > 0) {
        points += ret;
        jewels_drawboard(bj);
        jewels_putjewels(bj);
    }

    return points;
}

/*****************************************************************************
* jewels_exchange() lets a jewel and its neighbour change places.
******************************************************************************/
static void jewels_exchange(struct game_context* bj, int x, int y,
                            int horzmod, int vertmod) {
    struct tile *tile = &bj->playboard[y+1][x];
    struct tile *neighbour = &bj->playboard[y+1+vertmod][x+horzmod];
    int temp = tile->type;

    tile->type = neighbour->type;
    neighbour->type = temp;
}

#ifndef NATIVE_TOUCH
/*****************************************************************************
* jewels_swapjewels() swaps two jewels as long as it results in points and
*     returns points earned.
******************************************************************************/
static unsigned int jewels_swapjewels(struct game_context* bj,
                                         int x, int y, int direc) {
    int k;
    int horzmod, vertmod;
    int movelen = 0;
    bool undo = false;
    unsigned int points = 0;
    long lasttick, currenttick;

    /* check for invalid parameters */
    if(x < 0 || x >= BJ_WIDTH || y < 0 || y >= BJ_HEIGHT-1 ||
       direc < SWAP_UP || direc > SWAP_LEFT) {
        return 0;
    }

    /* check for invalid directions */
    if((x == 0 && direc == SWAP_LEFT) ||
       (x == BJ_WIDTH-1 && direc == SWAP_RIGHT) ||
       (y == 0 && direc == SWAP_UP) ||
       (y == BJ_HEIGHT-2 && direc == SWAP_DOWN)) {
        return 0;
    }

    /* set direction variables */
    horzmod = 0;
    vertmod = 0;
    switch(direc) {
        case SWAP_UP:
            vertmod = -1;
            movelen = TILE_HEIGHT;
            break;
        case SWAP_RIGHT:
            horzmod = 1;
            movelen = TILE_WIDTH;
            break;
        case SWAP_DOWN:
            vertmod = 1;
            movelen = TILE_HEIGHT;
            break;
        case SWAP_LEFT:
            horzmod = -1;
            movelen = TILE_WIDTH;
            break;
    }

    while(true) {
        lasttick = *rb->current_tick;

        /* animate swapping jewels */
        for(k=0; k<=8; k++) {
            /* clear old position */
#ifdef HAVE_LCD_COLOR
            rb->lcd_set_foreground(jewels_bkgd[(x+y)%2]);
            rb->lcd_fillrect(x*TILE_WIDTH,
                             y*TILE_HEIGHT+YOFS,
                             TILE_WIDTH, TILE_HEIGHT);
            rb->lcd_set_foreground(jewels_bkgd[(x+horzmod+y+vertmod)%2]);
            rb->lcd_fillrect((x+horzmod)*TILE_WIDTH,
                             (y+vertmod)*TILE_HEIGHT+YOFS,
                             TILE_WIDTH, TILE_HEIGHT);
#else
            rb->lcd_set_drawmode(DRMODE_SOLID|DRMODE_INVERSEVID);
            rb->lcd_fillrect(x*TILE_WIDTH,
                             y*TILE_HEIGHT+YOFS,
                             TILE_WIDTH, TILE_HEIGHT);
            rb->lcd_fillrect((x+horzmod)*TILE_WIDTH,
                             (y+vertmod)*TILE_HEIGHT+YOFS,
                             TILE_WIDTH, TILE_HEIGHT);
            rb->lcd_set_drawmode(DRMODE_SOLID);
#endif
            /* draw new position */
#ifdef HAVE_LCD_COLOR
            rb->lcd_bitmap_transparent_part(jewels,
                           0, TILE_HEIGHT*(bj->playboard
                               [y+1+vertmod][x+horzmod].type),
                           STRIDE(  SCREEN_MAIN,
                                    BMPWIDTH_jewels, BMPHEIGHT_jewels),
                           (x+horzmod)*TILE_WIDTH-horzmod*
                               ((((movelen<<10)*k)/8)>>10),
                           (y+vertmod)*TILE_HEIGHT-vertmod*
                               ((((movelen<<10)*k)/8)>>10)+YOFS,
                           TILE_WIDTH, TILE_HEIGHT);
            rb->lcd_bitmap_transparent_part(jewels,
                           0, TILE_HEIGHT*(bj->playboard[y+1][x].type),
                           STRIDE(  SCREEN_MAIN,
                                    BMPWIDTH_jewels, BMPHEIGHT_jewels),
                           x*TILE_WIDTH+horzmod*
                               ((((movelen<<10)*k)/8)>>10),
                           y*TILE_HEIGHT+vertmod*
                               ((((movelen<<10)*k)/8)>>10)+YOFS,
                           TILE_WIDTH, TILE_HEIGHT);
#else
            rb->lcd_bitmap_part(jewels,
                           0, TILE_HEIGHT*(bj->playboard
                               [y+1+vertmod][x+horzmod].type),
                           STRIDE(  SCREEN_MAIN,
                                    BMPWIDTH_jewels, BMPHEIGHT_jewels),
                           (x+horzmod)*TILE_WIDTH-horzmod*
                               ((((movelen<<10)*k)/8)>>10),
                           (y+vertmod)*TILE_HEIGHT-vertmod*
                               ((((movelen<<10)*k)/8)>>10)+YOFS,
                           TILE_WIDTH, TILE_HEIGHT);
            rb->lcd_set_drawmode(DRMODE_FG);
            rb->lcd_bitmap_part(jewels,
                           0, TILE_HEIGHT*(bj->playboard[y+1][x].type),
                           STRIDE(  SCREEN_MAIN,
                                    BMPWIDTH_jewels, BMPHEIGHT_jewels),
                           x*TILE_WIDTH+horzmod*
                               ((((movelen<<10)*k)/8)>>10),
                           y*TILE_HEIGHT+vertmod*
                               ((((movelen<<10)*k)/8)>>10)+YOFS,
                           TILE_WIDTH, TILE_HEIGHT);
            rb->lcd_set_drawmode(DRMODE_SOLID);
#endif

            rb->lcd_update_rect(0, 0, TILE_WIDTH*8, LCD_HEIGHT);
            jewels_setcolors();

            /* framerate limiting */
            currenttick = *rb->current_tick;
            if(currenttick-lasttick < HZ/MAX_FPS) {
                rb->sleep((HZ/MAX_FPS)-(currenttick-lasttick));
            } else {
                rb->yield();
            }
            lasttick = currenttick;
        }

        /* swap jewels */
        jewels_exchange(bj, x, y, horzmod, vertmod);

        if(undo) break;

        points = jewels_runboard(bj);
        if(points == 0) {
            undo = true;
        } else {
            break;
        }
    }

    return points;
}

#endif /* !NATIVE_TOUCH */

/*****************************************************************************
* jewels_movesavail() uses pattern matching to see if there are any
*     available move left.
******************************************************************************/
static bool jewels_movesavail(struct game_context* bj) {
    int i, j;
    bool moves = false;
    int mytype;

    for(i=1; i<BJ_HEIGHT; i++) {
        for(j=0; j<BJ_WIDTH; j++) {
            mytype = bj->playboard[i][j].type;
            if(mytype == 0 || mytype > MAX_NUM_JEWELS) continue;

            /* check horizontal patterns */
            if(j <= BJ_WIDTH-3) {
                if(i > 1) {
                    if(bj->playboard[i-1][j+1].type == mytype) {
                        if(bj->playboard[i-1][j+2].type == mytype)
                            {moves = true; break;}
                        if(bj->playboard[i][j+2].type == mytype)
                            {moves = true; break;}
                    }
                    if(bj->playboard[i][j+1].type == mytype) {
                        if(bj->playboard[i-1][j+2].type == mytype)
                            {moves = true; break;}
                    }
                }

                if(j <= BJ_WIDTH-4) {
                    if(bj->playboard[i][j+3].type == mytype) {
                        if(bj->playboard[i][j+1].type == mytype)
                            {moves = true; break;}
                        if(bj->playboard[i][j+2].type == mytype)
                            {moves = true; break;}
                    }
                }

                if(i < BJ_HEIGHT-1) {
                    if(bj->playboard[i][j+1].type == mytype) {
                        if(bj->playboard[i+1][j+2].type == mytype)
                            {moves = true; break;}
                    }
                    if(bj->playboard[i+1][j+1].type == mytype) {
                        if(bj->playboard[i][j+2].type == mytype)
                            {moves = true; break;}
                        if(bj->playboard[i+1][j+2].type == mytype)
                            {moves = true; break;}
                    }
                }
            }

            /* check vertical patterns */
            if(i <= BJ_HEIGHT-3) {
                if(j > 0) {
                    if(bj->playboard[i+1][j-1].type == mytype) {
                        if(bj->playboard[i+2][j-1].type == mytype)
                            {moves = true; break;}
                        if(bj->playboard[i+2][j].type == mytype)
                            {moves = true; break;}
                    }
                    if(bj->playboard[i+1][j].type == mytype) {
                        if(bj->playboard[i+2][j-1].type == mytype)
                            {moves = true; break;}
                    }
                }

                if(i <= BJ_HEIGHT-4) {
                    if(bj->playboard[i+3][j].type == mytype) {
                        if(bj->playboard[i+1][j].type == mytype)
                            {moves = true; break;}
                        if(bj->playboard[i+2][j].type == mytype)
                            {moves = true; break;}
                    }
                }

                if(j < BJ_WIDTH-1) {
                    if(bj->playboard[i+1][j].type == mytype) {
                        if(bj->playboard[i+2][j+1].type == mytype)
                            {moves = true; break;}
                    }
                    if(bj->playboard[i+1][j+1].type == mytype) {
                        if(bj->playboard[i+2][j].type == mytype)
                            {moves = true; break;}
                        if (bj->playboard[i+2][j+1].type == mytype)
                            {moves = true; break;}
                    }
                }
            }
        }
        if(moves) break;
    }
    return moves;
}

/*****************************************************************************
* jewels_puzzle_is_finished() checks if the puzzle is finished.
******************************************************************************/
static bool jewels_puzzle_is_finished(struct game_context* bj) {
    unsigned int i, j;
    for(i=0; i<BJ_HEIGHT; i++) {
        for(j=0; j<BJ_WIDTH; j++) {
            int mytype = bj->playboard[i][j].type;
            if(mytype>MAX_NUM_JEWELS) {
                mytype -= MAX_NUM_JEWELS;
                if(mytype&PUZZLE_TILE_UP) {
                    if(i==0 || bj->playboard[i-1][j].type<=MAX_NUM_JEWELS ||
                       !((bj->playboard[i-1][j].type-MAX_NUM_JEWELS)
                         &PUZZLE_TILE_DOWN))
                        return false;
                }
                if(mytype&PUZZLE_TILE_DOWN) {
                    if(i==BJ_HEIGHT-1 ||
                       bj->playboard[i+1][j].type<=MAX_NUM_JEWELS ||
                       !((bj->playboard[i+1][j].type-MAX_NUM_JEWELS)
                         &PUZZLE_TILE_UP))
                        return false;
                }
                if(mytype&PUZZLE_TILE_LEFT) {
                    if(j==0 || bj->playboard[i][j-1].type<=MAX_NUM_JEWELS ||
                       !((bj->playboard[i][j-1].type-MAX_NUM_JEWELS)
                         &PUZZLE_TILE_RIGHT))
                        return false;
                }
                if(mytype&PUZZLE_TILE_RIGHT) {
                    if(j==BJ_WIDTH-1 ||
                       bj->playboard[i][j+1].type<=MAX_NUM_JEWELS ||
                       !((bj->playboard[i][j+1].type-MAX_NUM_JEWELS)
                         &PUZZLE_TILE_LEFT))
                        return false;
                }
            }
        }
    }
    return true;
}

/*****************************************************************************
* jewels_initlevel() initialises a level.
******************************************************************************/
static unsigned int jewels_initlevel(struct game_context* bj) {
    unsigned int points = 0;

    switch(bj->type) {
        case GAME_TYPE_NORMAL:
            bj->num_jewels = MAX_NUM_JEWELS;
            break;

        case GAME_TYPE_PUZZLE:
        {
            unsigned int i, j;
            struct puzzle_tile *tile;

            bj->num_jewels = puzzle_levels[bj->level-1].num_jewels;

            for(i=0; i<BJ_HEIGHT; i++) {
                for(j=0; j<BJ_WIDTH; j++) {
                    bj->playboard[i][j].type = (rb->rand()%bj->num_jewels)+1;
                    bj->playboard[i][j].falling = false;
                    bj->playboard[i][j].delete = false;
                }
            }
            jewels_runboard(bj);
            tile = puzzle_levels[bj->level-1].tiles;
            for(i=0; i<puzzle_levels[bj->level-1].num_tiles; i++, tile++) {
                bj->playboard[tile->y+1][tile->x].type = MAX_NUM_JEWELS
                                                         +tile->tile_type;
            }
        }
        break;
    }

    jewels_drawboard(bj);

    /* run the play board */
    jewels_putjewels(bj);
    points += jewels_runboard(bj);
    return points;
}

/*****************************************************************************
* jewels_init() initializes jewels data structures.
******************************************************************************/
static void jewels_init(struct game_context* bj) {
    /* seed the rand generator */


    bj->type = bj->tmp_type;
    bj->level = 1;
    bj->score = 0;
    bj->segments = 0;

#ifndef NATIVE_TOUCH
    jewels_setcolors();
#endif

    /* clear playing board */
    rb->memset(bj->playboard, 0, sizeof(bj->playboard));
    do {
        bj->score += jewels_initlevel(bj);
    } while(!jewels_movesavail(bj));
}

/*****************************************************************************
* jewels_nextlevel() advances the game to the next bj->level and returns
*     points earned.
******************************************************************************/
static void jewels_nextlevel(struct game_context* bj) {
    int i, x, y;
    unsigned int points = 0;

    switch(bj->type) {
        case GAME_TYPE_NORMAL:
            /* roll over score, change and display level */
            while(bj->score >= LEVEL_PTS) {
                bj->score -= LEVEL_PTS;
                bj->level++;
                jewels_showlevel(bj);
                jewels_drawboard(bj);
            }

            /* randomly clear some jewels */
            for(i=0; i<16; i++) {
                x = rb->rand()%8;
                y = rb->rand()%8;

                if(bj->playboard[y][x].type != 0) {
                    points++;
                    bj->playboard[y][x].type = 0;
                }
            }
            break;

        case GAME_TYPE_PUZZLE:
            bj->level++;
            jewels_showlevel(bj);
            break;
    }

    points += jewels_initlevel(bj);
    bj->score += points;
}

#ifndef NATIVE_TOUCH
static bool jewels_help(void)
{
    static char *help_text[] = {
        "Jewels", "", "Aim", "",
        "Swap", "pairs", "of", "jewels", "to", "form", "connected",
        "segments", "of", "three", "or", "more", "of", "the", "same",
        "type.", "",
        "The", "goal", "of", "the", "game", "is", "to", "score", "as", "many",
        "points", "as", "possible", "before", "running", "out", "of",
        "available", "moves.", "", "",
        "Controls", "",
        "Directions",
#ifdef JEWELS_SCROLLWHEEL
            "or", "scroll",
#endif
            "to", "move", "",
        HK_SELECT, "to", "select", "",
        HK_CANCEL, "to", "go", "to", "menu"
    };
    static struct style_text formation[]={
        { 0, TEXT_CENTER|TEXT_UNDERLINE },
        { 2, C_RED },
        { 42, C_RED },
        LAST_STYLE_ITEM
    };

    rb->lcd_setfont(FONT_UI);
    if (display_text(ARRAYLEN(help_text), help_text, formation, NULL, true))
        return true;
    rb->lcd_setfont(FONT_SYSFIXED);

    return false;
}

static bool _ingame;
static int jewels_menu_cb(int action,
                          const struct menu_item_ex *this_item,
                          struct gui_synclist *this_list)
{
    (void)this_list;
    int i = ((intptr_t)this_item);
    if(action == ACTION_REQUEST_MENUITEM
       && !_ingame && (i==0 || i==6))
        return ACTION_EXIT_MENUITEM;
    return action;
}
/*****************************************************************************
* jewels_game_menu() shows the game menu.
******************************************************************************/
static int jewels_game_menu(struct game_context* bj, bool ingame)
{
    rb->button_clear_queue();
    int choice = 0;

    _ingame = ingame;

    static struct opt_items mode[] = {
        { "Normal", -1 },
        { "Puzzle", -1 },
    };

    MENUITEM_STRINGLIST (main_menu, "Jewels", jewels_menu_cb,
                             "Resume Game",
                             "Start New Game",
                             "Mode",
                             "Help",
                             "High Scores",
                             "Playback Control",
                             "Quit without Saving",
                             "Quit");

    while (1) {
        int result = plugin_do_menu(&main_menu, &choice, NULL, false);
#ifdef PLUGIN_MENU_BACK
        if (result == GO_TO_PREVIOUS)   /* Back (the key, the theme's, the
                                         * swipe): as Resume in a game (not
                                         * one saved on the card), else as
                                         * Quit */
            result = (ingame && !resume_file) ? 0 : 7;
#endif
        switch (result) {
            case 0:
                jewels_setcolors();
                if(resume_file)
                    rb->remove(SAVE_FILE);
                return 0;
            case 1:
                jewels_init(bj);
                return 0;
            case 2:
                rb->set_option("Mode", &bj->tmp_type, RB_INT, mode, 2, NULL);
                break;
            case 3:
                if(jewels_help())
                    return 1;
                break;
            case 4:
                highscore_show(-1, highscores, NUM_SCORES, true);
                break;
            case 5:
                playback_control(NULL);
                break;
            case 6:
                return 1;
            case 7:
                if (ingame) {
                    rb->splash(HZ*1, "Saving game ...");
                    jewels_savegame(bj);
                }
                return 1;
            case MENU_ATTACHED_USB:
                return 1;
            default:
                break;
        }
    }
}

static int jewels_main(struct game_context* bj) {
    int button;
    int position;
    bool selected = false;
    int x=0, y=0;

    bool loaded = jewels_loadgame(bj);
    resume_file = loaded;
    if (jewels_game_menu(bj, loaded)!=0)
        return 0;

    resume_file = false;
    while(true) {
        /* refresh the board */
        jewels_drawboard(bj);

        /* display the cursor */
        if(selected) {
            rb->lcd_set_drawmode(DRMODE_COMPLEMENT);
            rb->lcd_fillrect(x*TILE_WIDTH, y*TILE_HEIGHT+YOFS,
                             TILE_WIDTH, TILE_HEIGHT);
            rb->lcd_set_drawmode(DRMODE_SOLID);
        } else {
            rb->lcd_drawrect(x*TILE_WIDTH, y*TILE_HEIGHT+YOFS,
                             TILE_WIDTH, TILE_HEIGHT);
        }
        rb->lcd_update_rect(x*TILE_WIDTH, y*TILE_HEIGHT+YOFS,
                            TILE_WIDTH, TILE_HEIGHT);

        /* handle game button presses */
        rb->yield();
        button = rb->button_get(true);
        switch(button){
            case JEWELS_LEFT:             /* move cursor left */
            case (JEWELS_LEFT|BUTTON_REPEAT):
                if(selected) {
                    bj->score += jewels_swapjewels(bj, x, y, SWAP_LEFT);
                    selected = false;
                } else {
                    x = (x+BJ_WIDTH-1)%BJ_WIDTH;
                }
                break;

            case JEWELS_RIGHT:            /* move cursor right */
            case (JEWELS_RIGHT|BUTTON_REPEAT):
                if(selected) {
                    bj->score += jewels_swapjewels(bj, x, y, SWAP_RIGHT);
                    selected = false;
                } else {
                    x = (x+1)%BJ_WIDTH;
                }
                break;

            case JEWELS_DOWN:             /* move cursor down */
            case (JEWELS_DOWN|BUTTON_REPEAT):
                if(selected) {
                    bj->score += jewels_swapjewels(bj, x, y, SWAP_DOWN);
                    selected = false;
                } else {
                    y = (y+1)%(BJ_HEIGHT-1);
                }
                break;

            case JEWELS_UP:               /* move cursor up */
            case (JEWELS_UP|BUTTON_REPEAT):
                if(selected) {
                    bj->score += jewels_swapjewels(bj, x, y, SWAP_UP);
                    selected = false;
                } else {
                    y = (y+(BJ_HEIGHT-1)-1)%(BJ_HEIGHT-1);
                }
                break;

#ifdef JEWELS_SCROLLWHEEL
            case JEWELS_PREV:             /* scroll backwards */
            case (JEWELS_PREV|BUTTON_REPEAT):
                if(!selected) {
                    if(x == 0) {
                        y = (y+(BJ_HEIGHT-1)-1)%(BJ_HEIGHT-1);
                    }
                    x = (x+BJ_WIDTH-1)%BJ_WIDTH;
                }
                break;

            case JEWELS_NEXT:             /* scroll forwards */
            case (JEWELS_NEXT|BUTTON_REPEAT):
                if(!selected) {
                    if(x == BJ_WIDTH-1) {
                        y = (y+1)%(BJ_HEIGHT-1);
                    }
                    x = (x+1)%BJ_WIDTH;
                }
                break;
#endif

#ifdef HAVE_PAD_BUTTONS
            case BUTTON_PAD_A:            /* toggle selected */
#endif
            case JEWELS_SELECT:           /* toggle selected */
                selected = !selected;
                break;

#ifdef JEWELS_RC_CANCEL
            case JEWELS_RC_CANCEL:
#endif
#ifdef HAVE_PAD_BUTTONS
            case BUTTON_PAD_MENU:         /* game menu */
            case BUTTON_PAD_HOME:
#endif
            case JEWELS_CANCEL:           /* end game */
                if (jewels_game_menu(bj, true)!=0)
                    return 0;
                break;

            default:
                if (rb->default_event_handler (button) == SYS_USB_CONNECTED)
                    return PLUGIN_USB_CONNECTED;
                break;
        }

        switch(bj->type) {
            case GAME_TYPE_NORMAL:
                if(bj->score >= LEVEL_PTS)
                    jewels_nextlevel(bj);
                break;
            case GAME_TYPE_PUZZLE:
                if (jewels_puzzle_is_finished(bj)) {
                    if (bj->level < NUM_PUZZLE_LEVELS) {
                        jewels_nextlevel(bj);
                    } else {
                        rb->splash(2*HZ, "Congratulations!");
                        rb->splash(2*HZ, "You have finished the game!");
                        if (jewels_game_menu(bj, false)!=0) {
                            return 0;
                        }
                    }
                break;
                }
        }

        if (!jewels_movesavail(bj)) {
            switch(bj->type) {
                case GAME_TYPE_NORMAL:
                    rb->splash(HZ*2, "Game Over!");
                    rb->lcd_clear_display();
                    bj->score += (bj->level-1)*LEVEL_PTS;
                    position=highscore_update(bj->score, bj->level, "",
                                              highscores, NUM_SCORES);
                    if (position != -1)
                    {
                        if (position == 0)
                            rb->splash(HZ*2, "New High Score");
                        highscore_show(position, highscores, NUM_SCORES, true);
                    }
                    break;
                case GAME_TYPE_PUZZLE:
                    rb->splash(2*HZ, "Game Over");
                    break;
            }
            if (jewels_game_menu(bj, false)!=0) {
                return 0;
            }
        }
    }
}

/* this is the plugin entry point */
enum plugin_status plugin_start(const void* parameter)
{
    (void)parameter;

    /* load high scores */
    highscore_load(SCORE_FILE, highscores, NUM_SCORES);

    rb->lcd_setfont(FONT_SYSFIXED);
#if LCD_DEPTH > 1
    rb->lcd_set_backdrop(NULL);
#endif

    struct game_context bj;
    bj.tmp_type = GAME_TYPE_NORMAL;
    jewels_main(&bj);
    highscore_save(SCORE_FILE, highscores, NUM_SCORES);
    rb->lcd_setfont(FONT_UI);

    return PLUGIN_OK;
}

#else /* NATIVE_TOUCH */

enum { ID_NEW_GAME = 1 };

enum {
    TICK_HZ = 30,               /* while something moves */
    SWAP_TICKS = HZ * 15 / 100,
    CLEAR_TICKS = HZ * 14 / 100,
    FALL_TICKS = HZ * 8 / 100,  /* for each row */
};

static struct game_context game;
static bool playing;            /* past the start menu */
static bool have_game;          /* one that can be gone on with, and saved */
static ui_text_id over_text;    /* the game is over, and why; or 0 */
static bool new_record;

/* A swap, a fall or a cleared line takes its time; until it is done the
 * board takes no other move */
static enum phase {
    IDLE, SWAPPING, RETURNING, CLEARING, FALLING
} phase;
static struct ui_anim motion;   /* pixels, or percent for CLEARING */

/* The two jewels of a swap: the one at x, y and its neighbour at dx, dy.
 * `motion` (or the finger) says how far apart from their places they are. */
static struct { int x, y, dx, dy; } pair;
static struct { int x, y; } selected = { -1, -1 };
static bool dragging;
static signed char clearing[BJ_HEIGHT][BJ_WIDTH];   /* types on their way out */

/* ---- jewels ---- */

/* Every kind has a shape of its own: half its width at some heights, both in
 * percent of the jewel's box, with straight lines between them */
struct outline_point { signed char y, half_width; };
#define MAX_POINTS 5

static const struct {
    ui_color color;
    struct outline_point points[MAX_POINTS];    /* none: a disc */
} jewel_looks[MAX_NUM_JEWELS] = {
    { 0xD8343F, { { 0, 0 } } },
    { 0x2F7FE0, { { 0, 0 }, { 50, 48 }, { 100, 0 } } },
    { 0x2FA85A, { { 4, 0 }, { 94, 50 } } },
    { 0xF0A818, { { 9, 41 }, { 91, 41 } } },
    { 0x9A4FD0, { { 1, 25 }, { 50, 50 }, { 99, 25 } } },
    { 0x2DBFC9, { { 0, 0 }, { 34, 15 }, { 50, 50 }, { 66, 15 }, { 100, 0 } } },
    { 0xF07FB4, { { 12, 27 }, { 38, 50 }, { 98, 0 } } },
};

/* Half the width at a height, in 1/16 px; -1 above and below the shape */
static int half_width_at(const struct outline_point *points, int size,
                         int y_sub)
{
    int y = y_sub * 100 / size;         /* 1/16 percent */

    for (int i = 0; i < MAX_POINTS - 1; i++) {
        int top = points[i].y * 16, bottom = points[i + 1].y * 16;
        int from = points[i].half_width, to = points[i + 1].half_width;

        if (bottom <= top)
            break;
        if (y >= top && y <= bottom)
            return (from * 16 + (to - from) * 16 * (y - top) /
                    (bottom - top)) * size / 100;
    }
    return -1;
}

static void draw_shape(struct rect r, int kind, ui_color color)
{
    const struct outline_point *points = jewel_looks[kind].points;
    int middle = UI_SUBPIXELS(r.x) + UI_SUBPIXELS(r.w) / 2;

    if (points[1].y == 0) {
        ui_circle_sub(middle, UI_SUBPIXELS(r.y) + UI_SUBPIXELS(r.h) / 2,
                      UI_SUBPIXELS(r.w) / 2, color, 255);
        return;
    }
    for (int row = 0; row < r.h; row++) {
        int half = half_width_at(points, r.h, UI_SUBPIXELS(row) + 8);
        int y = r.y + row, left = middle - half, right = middle + half;
        int first = (left + 15) / 16, last = right / 16;

        if (half < 0)
            continue;
        ui_fill((struct rect){ first, y, last - first, 1 }, color);
        /* the pixels its edges go through */
        ui_fill_alpha((struct rect){ first - 1, y, 1, 1 }, color,
                      (first * 16 - left) * 255 / 16);
        ui_fill_alpha((struct rect){ last, y, 1, 1 }, color,
                      (right - last * 16) * 255 / 16);
    }
}

/* A palette has no room for a rim and a facet of each colour */
#ifdef HAVE_LCD_PALETTE
#define RIM_COLOR(color)    ((ui_color)0x1B2026)
#define FACET_COLOR(color)  ((ui_color)0xFFFFFF)
#else
#define RIM_COLOR(color)    ui_mix(color, 0x000000, 45)
#define FACET_COLOR(color)  ui_mix(color, 0xFFFFFF, 45)
#endif

static void share_colors(void)
{
    ui_color colors[MAX_NUM_JEWELS];

    for (int i = 0; i < MAX_NUM_JEWELS; i++)
        colors[i] = jewel_looks[i].color;
    ui_use_colors(colors, MAX_NUM_JEWELS);
}

/* A dark rim, the jewel and a lit facet */
static void draw_jewel(struct rect cell, int kind, int percent)
{
    ui_color color = jewel_looks[kind].color;
    int size = (cell.w - 3) * percent / 100;

    draw_shape(rect_centered(cell, size, size), kind, RIM_COLOR(color));
    size -= 4;
    draw_shape(rect_centered(cell, size, size), kind, color);
    size = size * 45 / 100;
    draw_shape(rect_centered(cell, size, size), kind, FACET_COLOR(color));
}

/* A part of a puzzle: a plate with pipes to the sides that have to meet */
static void draw_puzzle_tile(struct rect cell, int sides)
{
    struct rect plate = rect_inset(cell, 1, 1);
    int x = rect_mid_x(cell), y = rect_mid_y(cell), width = cell.w / 4;
    ui_color pipe = 0xF2C64B;

    ui_fill_round(plate, 4, 0x3A4654);
    if (sides & PUZZLE_TILE_UP)
        ui_fill((struct rect){ x - width / 2, cell.y, width, y - cell.y },
                pipe);
    if (sides & PUZZLE_TILE_DOWN)
        ui_fill((struct rect){ x - width / 2, y, width,
                               rect_bottom(cell) - y }, pipe);
    if (sides & PUZZLE_TILE_LEFT)
        ui_fill((struct rect){ cell.x, y - width / 2, x - cell.x, width },
                pipe);
    if (sides & PUZZLE_TILE_RIGHT)
        ui_fill((struct rect){ x, y - width / 2, rect_right(cell) - x,
                               width }, pipe);
    ui_circle(x, y, width, pipe);
    ui_circle(x, y, width / 2, 0x3A4654);
}

static void draw_piece(struct rect cell, int type, int percent)
{
    if (type == 0 || !ui_visible(cell))
        return;
    if (type > MAX_NUM_JEWELS)
        draw_puzzle_tile(cell, type - MAX_NUM_JEWELS);
    else
        draw_jewel(cell, type - 1, percent);
}

/* ---- the board ---- */

struct layout { struct rect board, status; int cell; };

static struct layout make_layout(void)
{
    struct rect area = ui_screen_area();
    struct layout layout;

    rect_cut_top(&area, ui_metrics.header + 2);
    layout.cell = (LCD_WIDTH - 8) / BJ_WIDTH;
    int size = BJ_WIDTH * layout.cell;
    layout.board = (struct rect){ (LCD_WIDTH - size) / 2, area.y, size, size };
    rect_cut_top(&area, size + 4);
    layout.status = area;
    return layout;
}

/* The rows are those one sees: 0 is the one below the hidden row */
static struct rect cell_rect(const struct layout *layout, int x, int y)
{
    return (struct rect){ layout->board.x + x * layout->cell,
                          layout->board.y + y * layout->cell,
                          layout->cell, layout->cell };
}

static struct rect pair_rect(const struct layout *layout)
{
    return rect_union(cell_rect(layout, pair.x, pair.y),
                      cell_rect(layout, pair.x + pair.dx, pair.y + pair.dy));
}

/* What the present phase moves */
static struct rect moving_rect(const struct layout *layout)
{
    struct rect moving = { 0, 0, 0, 0 };

    if (phase == SWAPPING || phase == RETURNING)
        return pair_rect(layout);
    for (int y = -1; y < BJ_HEIGHT - 1; y++)
        for (int x = 0; x < BJ_WIDTH; x++) {
            struct rect r = cell_rect(layout, x, y);

            if (phase == FALLING ? !game.playboard[y + 1][x].falling
                                 : !clearing[y + 1][x])
                continue;
            if (phase == FALLING)
                r.h *= 2;
            moving = rect_is_empty(moving) ? r : rect_union(moving, r);
        }
    return rect_intersection(moving, layout->board);
}

static bool pair_moves(void)
{
    return dragging || phase == SWAPPING || phase == RETURNING;
}

static void draw_at(const struct layout *layout, int x, int y)
{
    const struct tile *tile = &game.playboard[y + 1][x];
    struct rect r = cell_rect(layout, x, y);
    int moved = ui_anim_value(&motion);

    if (phase == CLEARING && clearing[y + 1][x]) {
        draw_piece(r, clearing[y + 1][x], moved);
        return;
    }
    if (phase == FALLING && tile->falling)
        r.y += moved;
    else if (pair_moves() && x == pair.x && y == pair.y)
        r = rect_offset(r, pair.dx * moved, pair.dy * moved);
    else if (pair_moves() && x == pair.x + pair.dx && y == pair.y + pair.dy)
        r = rect_offset(r, -pair.dx * moved, -pair.dy * moved);
    draw_piece(r, tile->type, 100);
}

static void draw_board(const struct layout *layout)
{
    struct rect previous = ui_clip(layout->board);

    for (int y = 0; y < BJ_HEIGHT - 1; y++)
        for (int x = 0; x < BJ_WIDTH; x++)
            ui_fill(cell_rect(layout, x, y),
                    (x + y) % 2 ? ui_colors.surface : ui_colors.surface_high);
    if (selected.x >= 0)
        ui_outline_round(cell_rect(layout, selected.x, selected.y), 4, 2,
                         ui_colors.accent);
    for (int y = -1; y < BJ_HEIGHT - 1; y++)
        for (int x = 0; x < BJ_WIDTH; x++)
            if (y >= 0 || phase == FALLING)
                draw_at(layout, x, y);
    ui_clip_restore(previous);
    if (phase != IDLE && ui_anim_running(&motion))
        ui_animate(moving_rect(layout));
}

static void draw_status(struct rect area)
{
    bool normal = game.type == GAME_TYPE_NORMAL;
    struct rect line = rect_cut_top(&area, ui_metrics.text);
    int permille = normal ? game.score * 1000 / LEVEL_PTS
                          : game.level * 1000 / NUM_PUZZLE_LEVELS;
    char text[48], number[12], of[12];

    if (normal)
        rb->snprintf(text, sizeof(text), ui_tr(JEWELS_LEVEL), game.level);
    else {
        rb->snprintf(number, sizeof(number), "%d", game.level);
        rb->snprintf(of, sizeof(of), "%d", NUM_PUZZLE_LEVELS);
        ui_format(text, sizeof(text), ui_tr(JEWELS_PUZZLE_NUMBER), number, of);
    }
    ui_text(line, text, ui_colors.text_dim, UI_LEFT);
    if (normal) {
        rb->snprintf(text, sizeof(text), ui_tr(JEWELS_SCORE),
                     (game.level - 1) * LEVEL_PTS + game.score);
        ui_text(line, text, ui_colors.text, UI_RIGHT);
    }
    rect_cut_top(&area, 2);
    ui_progress(rect_cut_top(&area, 6), MIN(permille, 1000),
                ui_colors.accent);
}

static void draw_game_over(struct rect board)
{
    int gap = ui_metrics.gap;
    struct rect card = rect_centered(board, board.w - 4 * gap,
                                     2 * ui_metrics.text + ui_metrics.button +
                                     4 * gap);

    ui_fill_alpha(board, ui_colors.background, 140);
    ui_card(card, 0);
    card = rect_inset(card, gap, gap);
    ui_text(rect_cut_top(&card, ui_metrics.text), ui_tr(over_text),
            ui_colors.text, UI_CENTER);
    rect_cut_top(&card, gap);
    ui_text(rect_cut_top(&card, ui_metrics.text),
            ui_tr(new_record ? JEWELS_NEW_RECORD : JEWELS_GAME_OVER),
            new_record ? ui_colors.positive : ui_colors.text_dim, UI_CENTER);
    ui_button(rect_cut_bottom(&card, ui_metrics.button),
              ui_tr(JEWELS_NEW_GAME), UI_PRIMARY, ID_NEW_GAME);
}

static void board_draw(void)
{
    struct rect area = ui_screen_area();
    struct layout layout = make_layout();

    ui_header(&area, "Jewels", true);
    draw_board(&layout);
    draw_status(layout.status);
    if (over_text)
        draw_game_over(layout.board);
}

/* ---- the course of a move ---- */

static void redraw_board(void)
{
    struct layout layout = make_layout();

    ui_redraw_rect(layout.board);
    ui_redraw_rect(layout.status);
}

static void start_phase(enum phase next, int from, int to, int ticks,
                        enum ui_easing easing)
{
    phase = next;
    ui_anim_start(&motion, from, to, ticks, easing);
    ui_set_tick_rate(TICK_HZ);
    redraw_board();
}

static void finish_game(ui_text_id why)
{
    int score = (game.level - 1) * LEVEL_PTS + game.score;

    over_text = why;
    have_game = false;
    new_record = game.type == GAME_TYPE_NORMAL &&
                 highscore_update(score, game.level, "", highscores,
                                  NUM_SCORES) == 0;
}

/* The board is at rest: has the player done it? */
static void check_board(void)
{
    if (game.type == GAME_TYPE_NORMAL) {
        if (game.score >= LEVEL_PTS)
            jewels_nextlevel(&game);
    } else if (jewels_puzzle_is_finished(&game)) {
        if (game.level == NUM_PUZZLE_LEVELS) {
            finish_game(JEWELS_ALL_SOLVED);
            return;
        }
        jewels_nextlevel(&game);
    }
    if (!jewels_movesavail(&game))
        finish_game(JEWELS_NO_MORE_MOVES);
}

static void come_to_rest(void)
{
    phase = IDLE;
    ui_set_tick_rate(0);
    redraw_board();
}

/* Clear what is in line; false if nothing is */
static bool clear_lines(void)
{
    for (int y = 0; y < BJ_HEIGHT; y++)
        for (int x = 0; x < BJ_WIDTH; x++)
            clearing[y][x] = game.playboard[y][x].type;

    unsigned int points = jewels_clearjewels(&game);
    if (points == 0)
        return false;
    game.score += points;
    for (int y = 0; y < BJ_HEIGHT; y++)
        for (int x = 0; x < BJ_WIDTH; x++)
            if (game.playboard[y][x].type)
                clearing[y][x] = 0;
    start_phase(CLEARING, 100, 0, CLEAR_TICKS, UI_EASE_LINEAR);
    return true;
}

/* A row further down, or the lines the last fall made, or the end */
static void fall_or_clear(void)
{
    if (jewels_markfalling(&game)) {
        start_phase(FALLING, 0, make_layout().cell, FALL_TICKS,
                    UI_EASE_LINEAR);
    } else if (!clear_lines()) {
        come_to_rest();
        check_board();
    }
}

static void board_tick(void)
{
    if (ui_anim_running(&motion))
        return;
    switch (phase) {
    case SWAPPING:
        game.segments = 0;
        if (clear_lines())
            break;
        /* nothing in line: they go back */
        jewels_exchange(&game, pair.x, pair.y, pair.dx, pair.dy);
        start_phase(RETURNING, make_layout().cell, 0, SWAP_TICKS,
                    UI_EASE_IN_OUT);
        break;
    case FALLING:
        jewels_dropfalling(&game);
        fall_or_clear();
        break;
    case CLEARING:
        fall_or_clear();
        break;
    default:
        come_to_rest();
        break;
    }
}

/* Without the animation: the board is about to be saved */
static void settle_at_once(void)
{
    if (phase == SWAPPING)
        jewels_exchange(&game, pair.x, pair.y, pair.dx, pair.dy);
    if (phase == FALLING)
        jewels_dropfalling(&game);
    if (phase == FALLING || phase == CLEARING) {
        jewels_putjewels(&game);
        game.score += jewels_runboard(&game);
    }
    phase = IDLE;
}

/* ---- high scores ---- */

static void scores_draw(void)
{
    struct rect area = ui_screen_area();
    char score[24], level[32];

    ui_header(&area, ui_tr(JEWELS_HIGH_SCORES), false);
    if (!highscores[0].score) {
        ui_message(area, UI_ICON_STAR, ui_tr(JEWELS_NO_SCORES),
                   ui_tr(JEWELS_PLAY_NORMAL));
        return;
    }
    for (int i = 0; i < NUM_SCORES && highscores[i].score; i++) {
        rb->snprintf(score, sizeof(score), "%d.  %d", i + 1,
                     highscores[i].score);
        rb->snprintf(level, sizeof(level), ui_tr(JEWELS_LEVEL),
                     highscores[i].level);
        ui_list_row(rect_cut_top(&area, ui_metrics.row), UI_ICON_NONE, score,
                    level);
    }
}

static const struct ui_screen scores_screen = {
    .name = "scores", .draw = scores_draw,
};

/* ---- the menu ---- */

static void start_game(bool new_game)
{
    phase = IDLE;
    dragging = false;
    selected.x = -1;
    playing = have_game = true;
    over_text = 0;
    if (new_game)
        jewels_init(&game);
    rb->remove(SAVE_FILE);
    check_board();              /* it may have been saved in mid-move */
}

static void choose_mode(void)
{
    const char *const names[] = { ui_tr(JEWELS_NORMAL), ui_tr(JEWELS_PUZZLE) };
    int chosen = ui_choose(ui_tr(JEWELS_MODE), names, ARRAYLEN(names),
                           game.tmp_type);

    if (chosen >= 0)
        game.tmp_type = chosen;
}

/* false: the menu is done */
static bool run_menu(void)
{
    enum { RESUME, NEW_GAME, MODE, SCORES, QUIT_WITHOUT_SAVING, ENTRIES };
    const char *const names[ENTRIES] = {
        ui_tr(JEWELS_RESUME_GAME), ui_tr(JEWELS_START_NEW_GAME),
        ui_tr(game.tmp_type == GAME_TYPE_PUZZLE ? JEWELS_MODE_PUZZLE
                                                : JEWELS_MODE_NORMAL),
        ui_tr(JEWELS_HIGH_SCORES), ui_tr(LANG_QUIT_WITHOUT_SAVING),
    };
    int first = have_game ? RESUME : NEW_GAME;
    const struct ui_app_menu menu = {
        .title = "Jewels", .entries = names + first,
        .count = (have_game ? ENTRIES : QUIT_WITHOUT_SAVING) - first,
        .help = ui_tr(JEWELS_HELP), .about = ui_tr(JEWELS_ABOUT),
    };
    int chosen = ui_app_menu(&menu);

    switch (chosen < 0 ? chosen : chosen + first) {
    case RESUME:
        if (!playing)
            start_game(false);
        return false;
    case NEW_GAME:
        if (have_game && !ui_confirm(ui_tr(JEWELS_GIVE_UP)))
            return true;
        start_game(true);
        return false;
    case MODE:
        choose_mode();
        return true;
    case SCORES:
        ui_push(&scores_screen);
        return false;
    case QUIT_WITHOUT_SAVING:
        have_game = false;
        ui_quit();
        return false;
    default:
        if (!playing)
            ui_quit();
        return false;
    }
}

static void open_menu(void)
{
    while (run_menu())
        ;
}

static void board_enter(void)
{
    share_colors();
    if (!playing)
        open_menu();
    else if (phase != IDLE)
        ui_set_tick_rate(TICK_HZ);
}

/* ---- events ---- */

static bool on_board(int x, int y)
{
    return x >= 0 && x < BJ_WIDTH && y >= 0 && y < BJ_HEIGHT - 1;
}

/* The pair changes places from where it is on the screen now */
static void start_swap(int moved)
{
    selected.x = -1;
    dragging = false;
    jewels_exchange(&game, pair.x, pair.y, pair.dx, pair.dy);
    start_phase(SWAPPING, make_layout().cell - moved, 0, SWAP_TICKS,
                UI_EASE_OUT);
}

/* The jewel under the finger goes with it, up to its neighbour's place, and
 * the neighbour the other way */
static void drag(const struct ui_event *event)
{
    struct layout layout = make_layout();
    int across = event->x - event->start_x, down = event->y - event->start_y;
    bool sideways = abs(across) > abs(down);

    if (!rect_contains(layout.board, event->start_x, event->start_y))
        return;
    if (dragging)
        ui_redraw_rect(pair_rect(&layout));
    pair.x = (event->start_x - layout.board.x) / layout.cell;
    pair.y = (event->start_y - layout.board.y) / layout.cell;
    pair.dx = sideways ? (across > 0 ? 1 : -1) : 0;
    pair.dy = sideways ? 0 : down > 0 ? 1 : -1;
    dragging = on_board(pair.x + pair.dx, pair.y + pair.dy);
    if (!dragging)
        return;
    int moved = MIN(MAX(abs(across), abs(down)), layout.cell);
    ui_anim_start(&motion, moved, moved, 0, UI_EASE_LINEAR);
    ui_redraw_rect(pair_rect(&layout));
}

static void end_drag(void)
{
    int moved = ui_anim_value(&motion);

    if (moved >= make_layout().cell * 2 / 5) {
        start_swap(moved);
        return;
    }
    dragging = false;
    start_phase(RETURNING, moved, 0, SWAP_TICKS / 2, UI_EASE_OUT);
}

static void tap(int touch_x, int touch_y)
{
    struct layout layout = make_layout();

    if (!rect_contains(layout.board, touch_x, touch_y))
        return;
    int x = (touch_x - layout.board.x) / layout.cell;
    int y = (touch_y - layout.board.y) / layout.cell;
    int dx = x - selected.x, dy = y - selected.y;

    ui_redraw_rect(layout.board);
    if (selected.x < 0 || abs(dx) + abs(dy) > 1) {
        selected.x = x;
        selected.y = y;
    } else if (dx == 0 && dy == 0) {
        selected.x = -1;
    } else {
        pair.x = selected.x;
        pair.y = selected.y;
        pair.dx = dx;
        pair.dy = dy;
        start_swap(0);
    }
}

static bool touch_event(const struct ui_event *event)
{
    if (phase != IDLE || over_text)
        return false;
    switch (event->type) {
    case UI_TOUCH_DRAG:
        drag(event);
        break;
    case UI_TOUCH_UP:
        if (dragging)
            end_drag();
        else if (event->x == event->start_x && event->y == event->start_y)
            tap(event->x, event->y);    /* a slow one */
        break;
    case UI_TOUCH_TAP:
        tap(event->x, event->y);
        break;
    default:
        break;
    }
    return false;                       /* they redraw what changed */
}

/* A game controller moves the mark; Select, then a direction, swaps */
static bool controller_event(const struct ui_event *event)
{
    static bool picked;
    int dx = event->type == UI_KEY_RIGHT ? 1 : event->type == UI_KEY_LEFT ? -1
                                                                         : 0;
    int dy = event->type == UI_KEY_DOWN ? 1 : event->type == UI_KEY_UP ? -1
                                                                       : 0;

    if (event->type == UI_KEY_SELECT)
        picked = selected.x >= 0 && !picked;
    else if (dx == 0 && dy == 0)
        return false;
    if (phase != IDLE || over_text)
        return !over_text;
    if (selected.x < 0) {
        selected.x = selected.y = 0;
        picked = false;
    } else if (on_board(selected.x + dx, selected.y + dy) && (dx || dy)) {
        if (picked) {
            pair.x = selected.x;
            pair.y = selected.y;
            pair.dx = dx;
            pair.dy = dy;
            picked = false;
            start_swap(0);
            return true;
        }
        selected.x += dx;
        selected.y += dy;
    }
    return true;
}

static bool board_event(const struct ui_event *event)
{
    switch (event->type) {
    case UI_ACTIVATE:
        start_game(true);
        return true;
    case UI_KEY_MENU:
        open_menu();
        return true;
    default:
        return controller_event(event) || touch_event(event);
    }
}

static bool board_owns_drag(int x, int y)
{
    return x >= UI_BACK_EDGE && rect_contains(make_layout().board, x, y);
}

static void leave(enum plugin_status status)
{
    (void)status;
    if (playing && have_game) {
        settle_at_once();
        jewels_savegame(&game);
    }
    highscore_save(SCORE_FILE, highscores, NUM_SCORES);
}

static const struct ui_screen board_screen = {
    .name = "board", .enter = board_enter, .draw = board_draw,
    .event = board_event, .owns_drag = board_owns_drag, .tick = board_tick,
};

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_app jewels = {
        .name = "jewels", .first = &board_screen, .leave = leave,
        .texts = &jewels_texts,
    };

    (void)parameter;
    highscore_load(SCORE_FILE, highscores, NUM_SCORES);
    have_game = jewels_loadgame(&game);
    if (!have_game) {
        memset(&game, 0, sizeof(game));
        game.tmp_type = GAME_TYPE_NORMAL;
    }
    return ui_run(&jewels);
}

#endif /* NATIVE_TOUCH */
