/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2002 Vicentini Martin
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

/* Touch players with the plugin UI library: tap a tile (below) */
#if defined(HAVE_TOUCHSCREEN) && defined(HAVE_MODERN_PLUGINS)
#define NATIVE_TOUCH
#include "lib/ui/ui.h"
#include "plugintexts/sliding_puzzle.h"
#include "plugintexts/sliding_puzzle_english.h"
#endif
#ifdef HAVE_MODERN_PLUGINS
#include "lib/ui/ui_saved.h"
#endif

#ifndef NATIVE_TOUCH

/* variable button definitions */
#if (CONFIG_KEYPAD == IRIVER_H100_PAD) || \
      (CONFIG_KEYPAD == IRIVER_H300_PAD)
#define PUZZLE_QUIT BUTTON_OFF
#define PUZZLE_LEFT BUTTON_LEFT
#define PUZZLE_RIGHT BUTTON_RIGHT
#define PUZZLE_UP BUTTON_UP
#define PUZZLE_DOWN BUTTON_DOWN
#define PUZZLE_SHUFFLE BUTTON_SELECT
#define PUZZLE_PICTURE BUTTON_ON

#define PUZZLE_RC_QUIT BUTTON_RC_STOP

#elif (CONFIG_KEYPAD == IPOD_4G_PAD) || \
      (CONFIG_KEYPAD == IPOD_3G_PAD) || \
      (CONFIG_KEYPAD == IPOD_1G2G_PAD)
#define PUZZLE_QUIT    (BUTTON_SELECT | BUTTON_REPEAT)
#define PUZZLE_LEFT BUTTON_LEFT
#define PUZZLE_RIGHT BUTTON_RIGHT
#define PUZZLE_UP      BUTTON_MENU
#define PUZZLE_DOWN    BUTTON_PLAY
#define PUZZLE_SHUFFLE (BUTTON_SELECT | BUTTON_LEFT)
#define PUZZLE_PICTURE (BUTTON_SELECT | BUTTON_RIGHT)

#elif (CONFIG_KEYPAD == IAUDIO_X5M5_PAD)
#define PUZZLE_QUIT BUTTON_POWER
#define PUZZLE_LEFT BUTTON_LEFT
#define PUZZLE_RIGHT BUTTON_RIGHT
#define PUZZLE_UP BUTTON_UP
#define PUZZLE_DOWN BUTTON_DOWN
#define PUZZLE_SHUFFLE BUTTON_REC
#define PUZZLE_PICTURE BUTTON_PLAY

#elif (CONFIG_KEYPAD == GIGABEAT_PAD)
#define PUZZLE_QUIT BUTTON_POWER
#define PUZZLE_LEFT BUTTON_LEFT
#define PUZZLE_RIGHT BUTTON_RIGHT
#define PUZZLE_UP BUTTON_UP
#define PUZZLE_DOWN BUTTON_DOWN
#define PUZZLE_SHUFFLE BUTTON_SELECT
#define PUZZLE_PICTURE BUTTON_A

#elif (CONFIG_KEYPAD == SANSA_E200_PAD) || \
(CONFIG_KEYPAD == SANSA_C200_PAD)
#define PUZZLE_QUIT BUTTON_POWER
#define PUZZLE_LEFT BUTTON_LEFT
#define PUZZLE_RIGHT BUTTON_RIGHT
#define PUZZLE_UP BUTTON_UP
#define PUZZLE_DOWN BUTTON_DOWN
#define PUZZLE_SHUFFLE BUTTON_REC
#define PUZZLE_PICTURE BUTTON_SELECT

#elif (CONFIG_KEYPAD == SANSA_FUZE_PAD)
#define PUZZLE_QUIT (BUTTON_HOME|BUTTON_REPEAT)
#define PUZZLE_LEFT BUTTON_LEFT
#define PUZZLE_RIGHT BUTTON_RIGHT
#define PUZZLE_UP BUTTON_UP
#define PUZZLE_DOWN BUTTON_DOWN
#define PUZZLE_SHUFFLE BUTTON_SELECT|BUTTON_DOWN
#define PUZZLE_PICTURE BUTTON_SELECT

#elif (CONFIG_KEYPAD == SANSA_CLIP_PAD)
#define PUZZLE_QUIT BUTTON_POWER
#define PUZZLE_LEFT BUTTON_LEFT
#define PUZZLE_RIGHT BUTTON_RIGHT
#define PUZZLE_UP BUTTON_UP
#define PUZZLE_DOWN BUTTON_DOWN
#define PUZZLE_SHUFFLE BUTTON_HOME
#define PUZZLE_PICTURE BUTTON_SELECT

#elif (CONFIG_KEYPAD == SANSA_M200_PAD)
#define PUZZLE_QUIT BUTTON_POWER
#define PUZZLE_LEFT BUTTON_LEFT
#define PUZZLE_RIGHT BUTTON_RIGHT
#define PUZZLE_UP BUTTON_UP
#define PUZZLE_DOWN BUTTON_DOWN
#define PUZZLE_SHUFFLE (BUTTON_SELECT | BUTTON_UP)
#define PUZZLE_PICTURE (BUTTON_SELECT | BUTTON_REL)

#elif (CONFIG_KEYPAD == IRIVER_H10_PAD)
#define PUZZLE_QUIT BUTTON_POWER
#define PUZZLE_LEFT BUTTON_LEFT
#define PUZZLE_RIGHT BUTTON_RIGHT
#define PUZZLE_UP BUTTON_SCROLL_UP
#define PUZZLE_DOWN BUTTON_SCROLL_DOWN
#define PUZZLE_SHUFFLE BUTTON_REW
#define PUZZLE_PICTURE BUTTON_PLAY

#elif (CONFIG_KEYPAD == GIGABEAT_S_PAD) || \
      (CONFIG_KEYPAD == SAMSUNG_YPR0_PAD)
#define PUZZLE_QUIT BUTTON_BACK
#define PUZZLE_LEFT BUTTON_LEFT
#define PUZZLE_RIGHT BUTTON_RIGHT
#define PUZZLE_UP BUTTON_UP
#define PUZZLE_DOWN BUTTON_DOWN
#define PUZZLE_SHUFFLE BUTTON_SELECT
#define PUZZLE_PICTURE BUTTON_MENU

#elif (CONFIG_KEYPAD == MROBE100_PAD)
#define PUZZLE_QUIT BUTTON_POWER
#define PUZZLE_LEFT BUTTON_LEFT
#define PUZZLE_RIGHT BUTTON_RIGHT
#define PUZZLE_UP BUTTON_UP
#define PUZZLE_DOWN BUTTON_DOWN
#define PUZZLE_SHUFFLE BUTTON_SELECT
#define PUZZLE_PICTURE BUTTON_DISPLAY

#elif CONFIG_KEYPAD == IAUDIO_M3_PAD
#define PUZZLE_QUIT BUTTON_RC_REC
#define PUZZLE_LEFT BUTTON_RC_REW
#define PUZZLE_RIGHT BUTTON_RC_FF
#define PUZZLE_UP BUTTON_RC_VOL_UP
#define PUZZLE_DOWN BUTTON_RC_VOL_DOWN
#define PUZZLE_SHUFFLE BUTTON_RC_MODE
#define PUZZLE_PICTURE BUTTON_RC_MENU

#elif (CONFIG_KEYPAD == COWON_D2_PAD)
#define PUZZLE_QUIT BUTTON_POWER
#define PUZZLE_QUIT_TEXT "[POWER]"

#elif (CONFIG_KEYPAD == CREATIVE_ZENXFI3_PAD)
#define PUZZLE_QUIT BUTTON_POWER
#define PUZZLE_LEFT BUTTON_BACK
#define PUZZLE_RIGHT BUTTON_MENU
#define PUZZLE_UP BUTTON_UP
#define PUZZLE_DOWN BUTTON_DOWN
#define PUZZLE_SHUFFLE BUTTON_VOL_UP
#define PUZZLE_PICTURE BUTTON_PLAY

#elif CONFIG_KEYPAD == PHILIPS_HDD1630_PAD
#define PUZZLE_QUIT BUTTON_POWER
#define PUZZLE_LEFT BUTTON_LEFT
#define PUZZLE_RIGHT BUTTON_RIGHT
#define PUZZLE_UP BUTTON_UP
#define PUZZLE_DOWN BUTTON_DOWN
#define PUZZLE_SHUFFLE BUTTON_VIEW
#define PUZZLE_PICTURE BUTTON_MENU

#elif CONFIG_KEYPAD == PHILIPS_HDD6330_PAD
#define PUZZLE_QUIT BUTTON_POWER
#define PUZZLE_LEFT BUTTON_LEFT
#define PUZZLE_RIGHT BUTTON_RIGHT
#define PUZZLE_UP BUTTON_UP
#define PUZZLE_DOWN BUTTON_DOWN
#define PUZZLE_SHUFFLE BUTTON_NEXT
#define PUZZLE_PICTURE BUTTON_MENU

#elif CONFIG_KEYPAD == PHILIPS_SA9200_PAD
#define PUZZLE_QUIT BUTTON_POWER
#define PUZZLE_LEFT BUTTON_PREV
#define PUZZLE_RIGHT BUTTON_NEXT
#define PUZZLE_UP BUTTON_UP
#define PUZZLE_DOWN BUTTON_DOWN
#define PUZZLE_SHUFFLE BUTTON_RIGHT
#define PUZZLE_PICTURE BUTTON_MENU

#elif CONFIG_KEYPAD == ONDAVX747_PAD || \
CONFIG_KEYPAD == ONDAVX777_PAD || \
CONFIG_KEYPAD == MROBE500_PAD
#define PUZZLE_QUIT BUTTON_POWER
#define PUZZLE_QUIT_TEXT "[POWER]"

#elif CONFIG_KEYPAD == TS28_PAD
#define PUZZLE_QUIT BUTTON_BACK
#define PUZZLE_QUIT_TEXT "[BACK]"

#elif (CONFIG_KEYPAD == SAMSUNG_YH820_PAD) || \
      (CONFIG_KEYPAD == SAMSUNG_YH92X_PAD)
#define PUZZLE_QUIT    BUTTON_REW
#define PUZZLE_LEFT    BUTTON_LEFT
#define PUZZLE_RIGHT   BUTTON_RIGHT
#define PUZZLE_UP      BUTTON_UP
#define PUZZLE_DOWN    BUTTON_DOWN
#define PUZZLE_SHUFFLE BUTTON_FFWD
#define PUZZLE_PICTURE BUTTON_PLAY

#elif (CONFIG_KEYPAD == PBELL_VIBE500_PAD)
#define PUZZLE_QUIT    BUTTON_REC
#define PUZZLE_LEFT    BUTTON_PREV
#define PUZZLE_RIGHT   BUTTON_NEXT
#define PUZZLE_UP      BUTTON_UP
#define PUZZLE_DOWN    BUTTON_DOWN
#define PUZZLE_SHUFFLE BUTTON_CANCEL
#define PUZZLE_PICTURE BUTTON_MENU

#elif CONFIG_KEYPAD == MPIO_HD200_PAD
#define PUZZLE_QUIT    (BUTTON_REC | BUTTON_PLAY)
#define PUZZLE_LEFT BUTTON_VOL_DOWN
#define PUZZLE_RIGHT BUTTON_VOL_UP
#define PUZZLE_UP      BUTTON_REW
#define PUZZLE_DOWN    BUTTON_FF
#define PUZZLE_SHUFFLE BUTTON_REC
#define PUZZLE_PICTURE BUTTON_PLAY

#elif CONFIG_KEYPAD == MPIO_HD300_PAD
#define PUZZLE_QUIT    (BUTTON_MENU | BUTTON_REPEAT)
#define PUZZLE_LEFT BUTTON_FF
#define PUZZLE_RIGHT BUTTON_REW
#define PUZZLE_UP      BUTTON_DOWN
#define PUZZLE_DOWN    BUTTON_UP
#define PUZZLE_SHUFFLE BUTTON_ENTER
#define PUZZLE_PICTURE BUTTON_PLAY

#elif CONFIG_KEYPAD == SANSA_FUZEPLUS_PAD
#define PUZZLE_QUIT    BUTTON_POWER
#define PUZZLE_LEFT    BUTTON_LEFT
#define PUZZLE_RIGHT   BUTTON_RIGHT
#define PUZZLE_UP      BUTTON_UP
#define PUZZLE_DOWN    BUTTON_DOWN
#define PUZZLE_SHUFFLE BUTTON_PLAYPAUSE|BUTTON_REPEAT
#define PUZZLE_PICTURE BUTTON_SELECT|BUTTON_REPEAT

#elif CONFIG_KEYPAD == SANSA_CONNECT_PAD
#define PUZZLE_QUIT    BUTTON_POWER
#define PUZZLE_LEFT    BUTTON_LEFT
#define PUZZLE_RIGHT   BUTTON_RIGHT
#define PUZZLE_UP      BUTTON_UP
#define PUZZLE_DOWN    BUTTON_DOWN
#define PUZZLE_SHUFFLE BUTTON_VOL_DOWN
#define PUZZLE_PICTURE BUTTON_SELECT

#elif (CONFIG_KEYPAD == HM60X_PAD)
#define PUZZLE_QUIT    BUTTON_POWER
#define PUZZLE_LEFT    BUTTON_LEFT
#define PUZZLE_RIGHT   BUTTON_RIGHT
#define PUZZLE_UP      BUTTON_UP
#define PUZZLE_DOWN    BUTTON_DOWN
#define PUZZLE_SHUFFLE BUTTON_SELECT
#define PUZZLE_PICTURE (BUTTON_POWER|BUTTON_SELECT)

#elif (CONFIG_KEYPAD == HM801_PAD)
#define PUZZLE_QUIT    BUTTON_POWER
#define PUZZLE_LEFT    BUTTON_LEFT
#define PUZZLE_RIGHT   BUTTON_RIGHT
#define PUZZLE_UP      BUTTON_UP
#define PUZZLE_DOWN    BUTTON_DOWN
#define PUZZLE_SHUFFLE BUTTON_SELECT
#define PUZZLE_PICTURE BUTTON_PLAY

#elif (CONFIG_KEYPAD == SONY_NWZ_PAD)
#define PUZZLE_QUIT    BUTTON_BACK
#define PUZZLE_LEFT    BUTTON_LEFT
#define PUZZLE_RIGHT   BUTTON_RIGHT
#define PUZZLE_UP      BUTTON_UP
#define PUZZLE_DOWN    BUTTON_DOWN
#define PUZZLE_SHUFFLE BUTTON_POWER
#define PUZZLE_PICTURE BUTTON_PLAY

#elif (CONFIG_KEYPAD == CREATIVE_ZEN_PAD)
#define PUZZLE_QUIT    BUTTON_BACK
#define PUZZLE_LEFT    BUTTON_LEFT
#define PUZZLE_RIGHT   BUTTON_RIGHT
#define PUZZLE_UP      BUTTON_UP
#define PUZZLE_DOWN    BUTTON_DOWN
#define PUZZLE_SHUFFLE BUTTON_SHORTCUT
#define PUZZLE_PICTURE BUTTON_PLAYPAUSE

#elif (CONFIG_KEYPAD == DX50_PAD)
#define PUZZLE_QUIT (BUTTON_POWER|BUTTON_REL)
#define PUZZLE_SHUFFLE BUTTON_PLAY
#define PUZZLE_PICTURE BUTTON_RIGHT
#define PUZZLE_QUIT_TEXT "[Power]"

#elif CONFIG_KEYPAD == CREATIVE_ZENXFI2_PAD
#define PUZZLE_QUIT    BUTTON_POWER
#define PUZZLE_SHUFFLE BUTTON_MENU
#define PUZZLE_QUIT_TEXT    "[POWER]"
#define PUZZLE_SHUFFLE_TEXT "[MENU]"

#elif (CONFIG_KEYPAD == AGPTEK_ROCKER_PAD)
#define PUZZLE_QUIT    (BUTTON_POWER|BUTTON_REPEAT)
#define PUZZLE_LEFT    BUTTON_LEFT
#define PUZZLE_RIGHT   BUTTON_RIGHT
#define PUZZLE_UP      BUTTON_UP
#define PUZZLE_DOWN    BUTTON_DOWN
#define PUZZLE_SHUFFLE BUTTON_POWER
#define PUZZLE_PICTURE BUTTON_SELECT

#elif (CONFIG_KEYPAD == XDUOO_X3_PAD)
#define PUZZLE_QUIT    BUTTON_POWER
#define PUZZLE_LEFT    BUTTON_PREV
#define PUZZLE_RIGHT   BUTTON_NEXT
#define PUZZLE_UP      BUTTON_HOME
#define PUZZLE_DOWN    BUTTON_OPTION
#define PUZZLE_SHUFFLE (BUTTON_HOME | BUTTON_PWRALT)
#define PUZZLE_PICTURE BUTTON_PLAY

#elif (CONFIG_KEYPAD == XDUOO_X3II_PAD) || (CONFIG_KEYPAD == XDUOO_X20_PAD)
#define PUZZLE_QUIT    BUTTON_POWER
#define PUZZLE_LEFT    BUTTON_PREV
#define PUZZLE_RIGHT   BUTTON_NEXT
#define PUZZLE_UP      BUTTON_HOME
#define PUZZLE_DOWN    BUTTON_OPTION
#define PUZZLE_SHUFFLE (BUTTON_HOME | BUTTON_POWER)
#define PUZZLE_PICTURE BUTTON_PLAY

#elif (CONFIG_KEYPAD == IHIFI_770_PAD) || (CONFIG_KEYPAD == IHIFI_800_PAD)
#define PUZZLE_QUIT    BUTTON_POWER
#define PUZZLE_LEFT    BUTTON_HOME
#define PUZZLE_RIGHT   BUTTON_VOL_DOWN
#define PUZZLE_UP      BUTTON_PREV
#define PUZZLE_DOWN    BUTTON_NEXT
#define PUZZLE_SHUFFLE (BUTTON_HOME | BUTTON_POWER)
#define PUZZLE_PICTURE BUTTON_PLAY

#elif (CONFIG_KEYPAD == EROSQ_PAD)
#define PUZZLE_QUIT    BUTTON_POWER
#define PUZZLE_LEFT    BUTTON_SCROLL_BACK
#define PUZZLE_RIGHT   BUTTON_SCROLL_FWD
#define PUZZLE_UP      BUTTON_PREV
#define PUZZLE_DOWN    BUTTON_NEXT
#define PUZZLE_SHUFFLE BUTTON_BACK
#define PUZZLE_PICTURE BUTTON_PLAY

#elif CONFIG_KEYPAD == FIIO_M3K_PAD
#define PUZZLE_QUIT     BUTTON_POWER
#define PUZZLE_LEFT     BUTTON_LEFT
#define PUZZLE_RIGHT    BUTTON_RIGHT
#define PUZZLE_UP       BUTTON_UP
#define PUZZLE_DOWN     BUTTON_DOWN
#define PUZZLE_SHUFFLE  BUTTON_BACK
#define PUZZLE_PICTURE  BUTTON_PLAY

#elif CONFIG_KEYPAD == SHANLING_Q1_PAD || CONFIG_KEYPAD == HIBY_R3PROII_PAD || CONFIG_KEYPAD == HIDIZS_AP80MAX_PAD
/* use touchscreen */

#elif CONFIG_KEYPAD == MA_PAD
#define PUZZLE_QUIT     BUTTON_BACK
#define PUZZLE_LEFT     BUTTON_LEFT
#define PUZZLE_RIGHT    BUTTON_RIGHT
#define PUZZLE_UP       BUTTON_UP
#define PUZZLE_DOWN     BUTTON_DOWN
#define PUZZLE_SHUFFLE  BUTTON_MENU
#define PUZZLE_PICTURE  BUTTON_PLAY

#elif CONFIG_KEYPAD == RG_NANO_PAD
#define PUZZLE_QUIT     BUTTON_START
#define PUZZLE_LEFT     BUTTON_LEFT
#define PUZZLE_RIGHT    BUTTON_RIGHT
#define PUZZLE_UP       BUTTON_UP
#define PUZZLE_DOWN     BUTTON_DOWN
#define PUZZLE_SHUFFLE  BUTTON_B
#define PUZZLE_PICTURE  BUTTON_A

#elif CONFIG_KEYPAD == N3DS_PAD
#define PUZZLE_QUIT     BUTTON_BACK
#define PUZZLE_LEFT     BUTTON_LEFT
#define PUZZLE_RIGHT    BUTTON_RIGHT
#define PUZZLE_UP       BUTTON_UP
#define PUZZLE_DOWN     BUTTON_DOWN
#define PUZZLE_SHUFFLE  BUTTON_SELECT
#define PUZZLE_PICTURE  BUTTON_MENU

#elif CONFIG_KEYPAD == ECHO_R1_PAD
#define PUZZLE_QUIT     BUTTON_POWER
#define PUZZLE_LEFT     BUTTON_LEFT
#define PUZZLE_RIGHT    BUTTON_RIGHT
#define PUZZLE_UP       BUTTON_UP
#define PUZZLE_DOWN     BUTTON_DOWN
#define PUZZLE_SHUFFLE  BUTTON_SELECT
#define PUZZLE_PICTURE  BUTTON_START

#elif CONFIG_KEYPAD == YP3_PAD
#define PUZZLE_QUIT     (BUTTON_SELECT | BUTTON_REPEAT)
#define PUZZLE_LEFT     BUTTON_LEFT
#define PUZZLE_RIGHT    BUTTON_RIGHT
#define PUZZLE_UP       BUTTON_UP
#define PUZZLE_DOWN     BUTTON_DOWN
#ifdef TS17_LARK
/* The TS17's ring and centre share one ladder, so no ring chord can be
 * pressed there: vol+ (which can be held with a ring key) takes SELECT's
 * place in chords and a tap of on/off is pause/menu. */
#define PUZZLE_SHUFFLE  (BUTTON_VOL_UP | BUTTON_LEFT)
#define PUZZLE_PICTURE  (BUTTON_VOL_UP | BUTTON_RIGHT)
#elif defined(HAVE_GAME_KEYS)   /* Menu is A, Back is B */
#define PUZZLE_SHUFFLE  BUTTON_PAD_B
#define PUZZLE_PICTURE  BUTTON_PAD_A
#else
#define PUZZLE_SHUFFLE  (BUTTON_SELECT | BUTTON_LEFT)
#define PUZZLE_PICTURE  (BUTTON_SELECT | BUTTON_RIGHT)
#endif

#elif CONFIG_KEYPAD == PSP_PAD
#define PUZZLE_QUIT     BUTTON_BACK
#define PUZZLE_LEFT     BUTTON_LEFT
#define PUZZLE_RIGHT    BUTTON_RIGHT
#define PUZZLE_UP       BUTTON_UP
#define PUZZLE_DOWN     BUTTON_DOWN
#define PUZZLE_SHUFFLE  BUTTON_SELECT
#define PUZZLE_PICTURE  BUTTON_MENU

#else
#error No keymap defined!
#endif

#ifdef HAVE_TOUCHSCREEN
#ifndef PUZZLE_QUIT
#define PUZZLE_QUIT    BUTTON_TOPLEFT
#endif
#ifndef PUZZLE_LEFT
#define PUZZLE_LEFT    BUTTON_MIDLEFT
#endif
#ifndef PUZZLE_RIGHT
#define PUZZLE_RIGHT   BUTTON_MIDRIGHT
#endif
#ifndef PUZZLE_UP
#define PUZZLE_UP      BUTTON_TOPMIDDLE
#endif
#ifndef PUZZLE_DOWN
#define PUZZLE_DOWN    BUTTON_BOTTOMMIDDLE
#endif
#ifndef PUZZLE_SHUFFLE
#define PUZZLE_SHUFFLE BUTTON_BOTTOMLEFT
#endif
#ifndef PUZZLE_PICTURE
#define PUZZLE_PICTURE BUTTON_CENTER
#endif
#ifndef PUZZLE_QUIT_TEXT
#define PUZZLE_QUIT_TEXT "[TOPLEFT]"
#endif
#ifndef PUZZLE_SHUFFLE_TEXT
#define PUZZLE_SHUFFLE_TEXT "[BOTTOMLEFT]"
#endif
#ifndef PUZZLE_PICTURE_TEXT
#define PUZZLE_PICTURE_TEXT "[CENTER]"
#endif
#endif
#endif /* !NATIVE_TOUCH */

#ifdef HAVE_ALBUMART
#include "lib/read_image.h"
#define READ_IMAGE read_image_file
#else
#define READ_IMAGE rb->read_bmp_file
#endif

#ifdef NATIVE_TOUCH     /* the default picture is drawn, not a bitmap */
#define IMAGE_WIDTH  MIN(LCD_WIDTH, LCD_HEIGHT)
#define IMAGE_HEIGHT IMAGE_WIDTH
#else
#include "pluginbitmaps/sliding_puzzle.h"
#define IMAGE_WIDTH BMPWIDTH_sliding_puzzle
#define IMAGE_HEIGHT BMPHEIGHT_sliding_puzzle
#endif
#define IMAGE_SIZE IMAGE_WIDTH

/* use a square image, (the default Archos bitmap looks square on its display)
   Puzzle image dimension is min(lcd_height,lcd_width)
   4x4 is more convenient for square puzzles
   Note: sliding_puzzle.bmp should be evenly divisible by SPOTS_X
   and SPOTS_Y, otherwise lcd_bitmap_part stride won't be correct */
#define SPOTS_X 4
#define SPOTS_Y 4
#define SPOTS_WIDTH  (IMAGE_WIDTH / SPOTS_X)
#define SPOTS_HEIGHT (IMAGE_HEIGHT / SPOTS_Y)
#define NUM_SPOTS    (SPOTS_X*SPOTS_Y)
#define HOLE_ID      (NUM_SPOTS)
#define INITIAL_HOLE (HOLE_ID-1)

enum picmodes
{
    PICMODE_NUMERALS = 0,
    PICMODE_INITIAL_PICTURE,
    PICMODE_DEFAULT_PICTURE,
#ifdef HAVE_ALBUMART
    PICMODE_ALBUM_ART,
#endif
//    PICMODE_RANDOM,
    PICMODE_LAST_XXX /* placeholder */
};

#ifdef NATIVE_TOUCH
static const ui_text_id picmode_descriptions[] = {
    [PICMODE_NUMERALS] = SLIDING_PUZZLE_NUMERALS,
    [PICMODE_INITIAL_PICTURE] = SLIDING_PUZZLE_VIEWER_PICTURE,
    [PICMODE_DEFAULT_PICTURE] = SLIDING_PUZZLE_DEFAULT_PICTURE,
#ifdef HAVE_ALBUMART
    [PICMODE_ALBUM_ART] = SLIDING_PUZZLE_ALBUM_ART,
#endif
};
#else
static const char* const picmode_descriptions[] = {
    "Numerals",
    "Viewer Picture",
    "Default Picture",
#ifdef HAVE_ALBUMART
    "Album Art",
#endif
    "Shouldn't Get Here",
};
#endif

static int spots[NUM_SPOTS];
static int hole = INITIAL_HOLE, moves;
static enum picmodes picmode = PICMODE_INITIAL_PICTURE;
#ifndef NATIVE_TOUCH
static unsigned char s[32];
static int num_font = FONT_UI;
static int moves_font = FONT_UI;
static int moves_y = 0;
#endif

static unsigned char *img_buf;
static size_t img_buf_len;
#ifdef HAVE_ALBUMART
static char albumart_path[MAX_PATH+1];
#endif
static char img_buf_path[MAX_PATH+1];

static const fb_data * puzzle_bmp_ptr;
/* initial_bmp_path points to selected bitmap if this game is launched
   as a viewer for a .bmp file, or NULL if game is launched regular way */
static const char * initial_bmp_path=NULL;

#ifdef HAVE_ALBUMART
static const char * get_albumart_bmp_path(void)
{
    struct mp3entry* track = rb->audio_current_track();
    /* Note rb->audio_current_track->path should never be null */
    if (!track || track->path[0] == '\0')
        return NULL;

    if (!rb->search_albumart_files(track, "", albumart_path, MAX_PATH ) )
        return NULL;

    albumart_path[ MAX_PATH ] = '\0';
    return albumart_path;
}
#endif

#if 0 /* unused */
static const char * get_random_bmp_path(void)
{
    return(initial_bmp_path);
}
#endif

static bool load_resize_bitmap(void)
{
    int rc;
    const char * filename = NULL;

    /* initially assume using the built-in default */
#ifdef NATIVE_TOUCH
    puzzle_bmp_ptr = NULL;
#else
    puzzle_bmp_ptr = sliding_puzzle;
#endif

    switch( picmode ){
        /* some modes don't even need to touch disk and trivially succeed */
        case PICMODE_NUMERALS:
        case PICMODE_DEFAULT_PICTURE:
        default:
            return(true);

#ifdef HAVE_ALBUMART
        case PICMODE_ALBUM_ART:
            filename = get_albumart_bmp_path();
            break;
#endif
/*
        case PICMODE_RANDOM:
            if(NULL == (filename=get_random_bmp_path()) )
                filename = initial_bmp_path;
            break;
*/
        case PICMODE_INITIAL_PICTURE:
            filename = initial_bmp_path;
            break;
    };

    if( filename != NULL )
    {
        /* if we already loaded image before, don't touch disk */
        if( 0 == rb->strcmp( filename, img_buf_path ) )
        {
            puzzle_bmp_ptr = (const fb_data *)img_buf;
            return true;
        }

        struct bitmap main_bitmap;
        rb->memset(&main_bitmap,0,sizeof(struct bitmap));
        main_bitmap.data = img_buf;

        main_bitmap.width = IMAGE_WIDTH;
        main_bitmap.height = IMAGE_HEIGHT;

        rc = READ_IMAGE( filename, &main_bitmap,
                         img_buf_len,
                         FORMAT_NATIVE|FORMAT_RESIZE|FORMAT_DITHER,
                         NULL);
        if( rc > 0 )
        {
            puzzle_bmp_ptr = (const fb_data *)img_buf;
            rb->strcpy( img_buf_path, filename );
            return true;
        }
    }

    /* something must have failed. get_albumart_bmp_path could return
       NULL if albumart doesn't exist or couldn't be loaded, or
       read_bmp_file could have failed.  return false and caller should
       try the next mode (PICMODE_DEFAULT_PICTURE and PICMODE_NUMERALS will
       always succeed) */
    return false;
}

#ifndef NATIVE_TOUCH
/* draws a spot at the coordinates (x,y), range of p is 1-20 */
static void draw_spot(int p, int x, int y)
{
    int w, h;

    if (p == HOLE_ID)
    {
#if LCD_DEPTH==1
        /* the bottom-right cell of the default sliding_puzzle image is
           an appropriate hole graphic */
        rb->lcd_bitmap_part(sliding_puzzle, ((p-1)%SPOTS_X)*SPOTS_WIDTH,
                    ((p-1)/SPOTS_X)*SPOTS_HEIGHT,
                    STRIDE( SCREEN_MAIN,
                            BMPWIDTH_sliding_puzzle, BMPHEIGHT_sliding_puzzle),
                    x, y, SPOTS_WIDTH, SPOTS_HEIGHT);
#else
        /* just draw a black rectangle */
        int old_fg = rb->lcd_get_foreground();
        rb->lcd_set_foreground(LCD_BLACK);
        rb->lcd_fillrect(x,y,SPOTS_WIDTH,SPOTS_HEIGHT);
        rb->lcd_set_foreground(LCD_WHITE);
        rb->lcd_drawrect(x,y,SPOTS_WIDTH,SPOTS_HEIGHT);
        rb->lcd_set_foreground(old_fg);
#endif
    }
    else if (picmode != PICMODE_NUMERALS)
    {
        rb->lcd_bitmap_part( puzzle_bmp_ptr, ((p-1)%SPOTS_X)*SPOTS_WIDTH,
                     ((p-1)/SPOTS_X)*SPOTS_HEIGHT,
                     STRIDE( SCREEN_MAIN,
                             BMPWIDTH_sliding_puzzle, BMPHEIGHT_sliding_puzzle),
                     x, y, SPOTS_WIDTH, SPOTS_HEIGHT);
    } else {
        rb->lcd_drawrect(x, y, SPOTS_WIDTH, SPOTS_HEIGHT);
        rb->lcd_set_drawmode(DRMODE_SOLID|DRMODE_INVERSEVID);
        rb->lcd_fillrect(x+1, y+1, SPOTS_WIDTH-2, SPOTS_HEIGHT-2);
        rb->lcd_set_drawmode(DRMODE_SOLID);
        rb->snprintf(s, sizeof(s), "%d", p);
        rb->lcd_setfont(num_font);
        rb->lcd_getstringsize(s, &w, &h);
        rb->lcd_putsxy(x + (SPOTS_WIDTH/2) - w / 2,
                       y + (SPOTS_HEIGHT/2) - h / 2, s);
    }
}

#endif /* !NATIVE_TOUCH */

/* check if the puzzle is solved */
static bool puzzle_finished(void)
{
    int i;
    for (i=0; i<NUM_SPOTS; i++)
    if (spots[i] != (i+1))
        return false;
    return true;
}

/* the piece at `from`, a neighbour of the hole, changes places with it */
static void move_into_hole(int from)
{
    spots[hole] = spots[from];
    spots[from] = HOLE_ID;
    hole = from;
    moves++;
}

#ifndef NATIVE_TOUCH
/* move a piece in any direction */
static void move_spot(int x, int y)
{
    int i, w;
    int piece = spots[hole-x-SPOTS_X*y];

    move_into_hole(hole-x-SPOTS_X*y);
    rb->lcd_setfont(moves_font);
#if LCD_WIDTH > LCD_HEIGHT
    rb->snprintf(s, sizeof(s), "%d", moves);
    w = rb->lcd_getstringsize(s, NULL, NULL);
    rb->lcd_putsxy((IMAGE_WIDTH+1+(LCD_WIDTH-IMAGE_WIDTH-1)/2) - w / 2,
                   moves_y, s);
#else
    (void)w;
    rb->lcd_putsxyf(3, moves_y, "Moves: %d", moves);
#endif
    for(i=1;i<=4;i++)
    {
       draw_spot(HOLE_ID,
                 (hole%SPOTS_X)*SPOTS_WIDTH,
                 (hole/SPOTS_X)*SPOTS_HEIGHT);
       draw_spot(piece,
                 (hole%SPOTS_X)*SPOTS_WIDTH + (i*x*SPOTS_WIDTH)/5,
                 (hole/SPOTS_X)*SPOTS_HEIGHT + (i*y*SPOTS_HEIGHT)/5);
       rb->lcd_update();
       rb->sleep(HZ/50);
    }
    draw_spot(HOLE_ID,
              (hole%SPOTS_X)*SPOTS_WIDTH,
              (hole/SPOTS_X)*SPOTS_HEIGHT);
    draw_spot(piece,
              ((hole%SPOTS_X)+x)*SPOTS_WIDTH,
              ((hole/SPOTS_X)+y)*SPOTS_HEIGHT);
    rb->lcd_update();
}

static void draw_playfield(void)
{
    int i, w;

    rb->lcd_clear_display();
    rb->lcd_setfont(moves_font);
#if LCD_WIDTH > LCD_HEIGHT
    rb->lcd_vline(IMAGE_WIDTH, 0, LCD_HEIGHT-1);
    w = rb->lcd_getstringsize("Moves", NULL, NULL);
    rb->lcd_putsxy((IMAGE_WIDTH+1+(LCD_WIDTH-IMAGE_WIDTH-1)/2) - w / 2,
                   10, "Moves");
    rb->snprintf(s, sizeof(s), "%d", moves);
    w = rb->lcd_getstringsize(s, NULL, NULL);
    rb->lcd_putsxy((IMAGE_WIDTH+1+(LCD_WIDTH-IMAGE_WIDTH-1)/2) - w / 2,
                   moves_y, s);
#else
    (void)w;
    rb->lcd_hline(0, LCD_WIDTH-1, IMAGE_HEIGHT);
    rb->lcd_putsxyf(3, moves_y, "Moves: %d", moves);
#endif

    /* draw spots to the lcd */
    for (i=0; i<NUM_SPOTS; i++)
        draw_spot(spots[i], (i%SPOTS_X)*SPOTS_WIDTH, (i/SPOTS_X)*SPOTS_HEIGHT);

    rb->lcd_update();
}

#endif /* !NATIVE_TOUCH */

/* a new order of the pieces that can be solved */
static void shuffle_spots(void)
{
    int i, r, temp, tsp[NUM_SPOTS];

    moves = 0;

    /* shuffle spots */
    for (i=NUM_SPOTS-1; i>=0; i--) {
        r = (rb->rand() % (i+1));

        temp = spots[r];
        spots[r] = spots[i];
        spots[i] = temp;

        if (spots[i]==HOLE_ID)
            hole = i;
    }

    /* test if the puzzle is solvable */
    for (i=0; i<NUM_SPOTS; i++)
        tsp[i] = spots[i];
    r=0;

    /* First, check if the problem has even or odd parity,
       depending on where the empty square is */
    if ((((SPOTS_X-1)-hole%SPOTS_X) + ((SPOTS_Y-1)-hole/SPOTS_X))%2 == 1)
        ++r;

    /* Now check how many swaps we need to solve it */
    for (i=0; i<NUM_SPOTS-1; i++) {
        while (tsp[i] != (i+1)) {
            temp = tsp[i];
            tsp[i] = tsp[temp-1];
            tsp[temp-1] = temp;
            ++r;
        }
    }

    /* if the random puzzle isn't solvable just change two spots */
    if (r%2 == 1) {
        if (spots[0]!=HOLE_ID && spots[1]!=HOLE_ID) {
            temp = spots[0];
            spots[0] = spots[1];
            spots[1] = temp;
        } else {
            temp = spots[2];
            spots[2] = spots[3];
            spots[3] = temp;
        }
    }
}

#ifdef HAVE_MODERN_PLUGINS
/* The game goes on at the next start, but for a picture opened from the card */
static struct {
    int moves, picture;
    unsigned char spots[NUM_SPOTS];
} kept;
static struct ui_saved kept_file = {
    .path = PLUGIN_GAMES_DATA_DIR "/sliding_puzzle.save",
    .parts = { { &kept, sizeof(kept) } },
};

static void keep_game(void)
{
    if (initial_bmp_path)
        return;
    kept.moves = moves;
    kept.picture = picmode;
    for (int i = 0; i < NUM_SPOTS; i++)
        kept.spots[i] = spots[i];
    ui_saved_store(&kept_file);
}

/* Is each piece there once? */
static bool kept_is_whole(void)
{
    bool is_there[NUM_SPOTS + 1] = { false };

    for (int i = 0; i < NUM_SPOTS; i++) {
        int piece = kept.spots[i];

        if (piece < 1 || piece > NUM_SPOTS || is_there[piece])
            return false;
        is_there[piece] = true;
    }
    return true;
}

/* false: there is none, or it was finished. A picture that is gone, such as
 * an album's, is the drawn one now. */
static bool go_on(void)
{
    if (initial_bmp_path || !ui_saved_load(&kept_file) || !kept_is_whole())
        return false;
    for (int i = 0; i < NUM_SPOTS; i++) {
        spots[i] = kept.spots[i];
        if (spots[i] == HOLE_ID)
            hole = i;
    }
    moves = MAX(kept.moves, 0);
    if (kept.picture >= 0 && kept.picture < PICMODE_LAST_XXX &&
        kept.picture != PICMODE_INITIAL_PICTURE)
        picmode = kept.picture;
    if (!load_resize_bitmap()) {
        picmode = PICMODE_DEFAULT_PICTURE;
        load_resize_bitmap();
    }
    return !puzzle_finished();
}
#endif

#ifndef NATIVE_TOUCH
/* initializes the puzzle */
static void puzzle_init(void)
{
    shuffle_spots();
    draw_playfield();
}

#ifdef HAVE_MODERN_PLUGINS
/* The player gives the card to USB, or switches off */
static void keep_before(void *unused)
{
    (void)unused;
    keep_game();
}
#endif

/* the main game loop */
static int puzzle_loop(void)
{
    int button;
#if defined(PUZZLE_SHUFFLE_PICTURE_PRE)
    int lastbutton = BUTTON_NONE;
#endif
    bool load_success;

#ifdef HAVE_MODERN_PLUGINS
    if (go_on())
        draw_playfield();
    else
#endif
        puzzle_init();
    while(true) {
        button = rb->button_get(true);
        switch (button) {
#ifdef PUZZLE_RC_QUIT
            case PUZZLE_RC_QUIT:
#endif
            case PUZZLE_QUIT:
#ifdef HAVE_PAD_BUTTONS
            case BUTTON_PAD_MENU:
            case BUTTON_PAD_HOME:
#endif
                /* get out of here */
                return PLUGIN_OK;

            case PUZZLE_SHUFFLE:
#ifdef PUZZLE_SHUFFLE_PICTURE_PRE
                if (lastbutton != PUZZLE_SHUFFLE_PICTURE_PRE)
                    break;
#endif
#ifdef HAVE_PAD_BUTTONS
            case BUTTON_PAD_Y:
#endif
                /* mix up the pieces */
                puzzle_init();
                break;

            case PUZZLE_PICTURE:
#ifdef PUZZLE_SHUFFLE_PICTURE_PRE
                if (lastbutton != PUZZLE_SHUFFLE_PICTURE_PRE)
                    break;
#endif
#ifdef HAVE_PAD_BUTTONS
            case BUTTON_PAD_X:
#endif
                /* change picture */
                picmode = (picmode+1)%PICMODE_LAST_XXX;

                /* if load_resize_bitmap fails to load bitmap, try next picmode
                */
                do
                {
                    load_success = load_resize_bitmap();
                    if( !load_success )
                        picmode = (picmode+1)%PICMODE_LAST_XXX;
                }
                while( !load_success );

                /* tell the user what mode we picked in the end! */
                rb->splash(HZ,picmode_descriptions[ picmode ] );
                draw_playfield();
                break;

            case PUZZLE_LEFT:
                if ((hole%SPOTS_X)<(SPOTS_X-1) && !puzzle_finished())
                    move_spot(-1, 0);
                break;

            case PUZZLE_RIGHT:
                if ((hole%SPOTS_X)>0 && !puzzle_finished())
                    move_spot(1, 0);
                break;

            case PUZZLE_UP:
                if ((hole/SPOTS_X)<(SPOTS_Y-1) && !puzzle_finished())
                    move_spot(0, -1);
                break;

            case PUZZLE_DOWN:
                if ((hole/SPOTS_X)>0 && !puzzle_finished())
                    move_spot(0, 1);
                break;

            default:
#ifdef HAVE_MODERN_PLUGINS
                if (rb->default_event_handler_ex(button, keep_before, NULL) ==
                    SYS_USB_CONNECTED)
#else
                if (rb->default_event_handler(button) == SYS_USB_CONNECTED)
#endif
                    return PLUGIN_USB_CONNECTED;
                break;
        }
#if defined(PUZZLE_SHUFFLE_PICTURE_PRE)
        if (button != BUTTON_NONE)
            lastbutton = button;
#endif
    }
}

enum plugin_status plugin_start(
                                const void* parameter)
{
    int i, w, h;

    initial_bmp_path=(const char *)parameter;
    img_buf = rb->plugin_get_buffer(&img_buf_len);
    picmode = PICMODE_INITIAL_PICTURE;
    img_buf_path[0] = '\0';

    /* If launched as a viewer, just go straight to the game without
       bothering with the splash or instructions page */
    if(parameter==NULL)
    {
        /* if not launched as a viewer, use default puzzle, and show help */
        picmode = PICMODE_DEFAULT_PICTURE;

        /* print title */
        rb->lcd_getstringsize((unsigned char *)"Sliding Puzzle", &w, &h);
        w = (w+1)/2;
        h = (h+1)/2;
        rb->lcd_clear_display();
        rb->lcd_putsxy(LCD_WIDTH/2-w, (LCD_HEIGHT/2)-h,
                       (unsigned char *)"Sliding Puzzle");
        rb->lcd_update();
        rb->sleep(HZ);

        /* print instructions */
        rb->lcd_clear_display();
        rb->lcd_setfont(FONT_SYSFIXED);
#if (CONFIG_KEYPAD == IPOD_4G_PAD) || \
      (CONFIG_KEYPAD == IPOD_3G_PAD) || \
      (CONFIG_KEYPAD == IPOD_1G2G_PAD)
        rb->lcd_putsxy(0, 18, "Long [SELECT] to stop");
        rb->lcd_putsxy(0, 28, "[S-LEFT] shuffle");
        rb->lcd_putsxy(0, 38, "[S-RIGHT] change pic");
#elif (CONFIG_KEYPAD == IRIVER_H100_PAD) || \
      (CONFIG_KEYPAD == IRIVER_H300_PAD)
        rb->lcd_putsxy(0, 18, "[STOP] to stop");
        rb->lcd_putsxy(0, 28, "[SELECT] shuffle");
        rb->lcd_putsxy(0, 38, "[PLAY] change pic");
#elif CONFIG_KEYPAD == IAUDIO_X5M5_PAD
        rb->lcd_putsxy(0, 18, "[OFF] to stop");
        rb->lcd_putsxy(0, 28, "[REC] shuffle");
        rb->lcd_putsxy(0, 38, "[PLAY] change pic");
#elif CONFIG_KEYPAD == GIGABEAT_PAD
        rb->lcd_putsxy(0, 18, "[POWER] to stop");
        rb->lcd_putsxy(0, 28, "[SELECT] shuffle");
        rb->lcd_putsxy(0, 38, "[A] change pic");
#elif (CONFIG_KEYPAD == SANSA_E200_PAD) || \
      (CONFIG_KEYPAD == SANSA_C200_PAD)
        rb->lcd_putsxy(0, 18, "[OFF] to stop");
        rb->lcd_putsxy(0, 28, "[REC] shuffle");
        rb->lcd_putsxy(0, 38, "[SELECT] change pic");
#elif CONFIG_KEYPAD == IRIVER_H10_PAD
        rb->lcd_putsxy(0, 18, "[OFF] to stop");
        rb->lcd_putsxy(0, 28, "[REW] shuffle");
        rb->lcd_putsxy(0, 38, "[PLAY] change pic");
#elif CONFIG_KEYPAD == GIGABEAT_S_PAD || \
      CONFIG_KEYPAD == SAMSUNG_YPR0_PAD
        rb->lcd_putsxy(0, 18, "[BACK] to stop");
        rb->lcd_putsxy(0, 28, "[SELECT] shuffle");
        rb->lcd_putsxy(0, 38, "[MENU] change pic");
#elif CONFIG_KEYPAD == IAUDIO_M3_PAD
        rb->lcd_putsxy(0, 18, "[REC] to stop");
        rb->lcd_putsxy(0, 28, "[MODE] shuffle");
        rb->lcd_putsxy(0, 38, "[MENU] change pic");
#elif CONFIG_KEYPAD == RG_NANO_PAD
        rb->lcd_putsxy(0, 18, "[Start] to stop");
        rb->lcd_putsxy(0, 28, "[B] shuffle");
        rb->lcd_putsxy(0, 38, "[A] change pic");
#elif defined(HAVE_GAME_KEYS)
        rb->lcd_putsxy(0, 18, "Hold Center: stop");
        rb->lcd_putsxy(0, 28, "[BACK] shuffle");
        rb->lcd_putsxy(0, 38, "[MENU] change pic");
#elif CONFIG_KEYPAD == YP3_PAD
        rb->lcd_putsxy(0, 18, "Long [SELECT] stop");
        rb->lcd_putsxy(0, 28, "[SEL+LEFT] shuffle");
        rb->lcd_putsxy(0, 38, "[SEL+RIGHT] pic");
#endif
#ifdef HAVE_TOUCHSCREEN
        rb->lcd_putsxy(0, 18, PUZZLE_QUIT_TEXT " to stop");
        rb->lcd_putsxy(0, 28, PUZZLE_SHUFFLE_TEXT " shuffle");
        rb->lcd_putsxy(0, 38, PUZZLE_PICTURE_TEXT " change pic");
#endif
#ifdef HAVE_ALBUMART
        rb->lcd_putsxy(0,48,"    pic->albumart->num");
#else
        rb->lcd_putsxy(0,48,"    pic<->num");
#endif
        rb->lcd_update();
        rb->button_get_w_tmo(HZ*2);
    }

    hole = INITIAL_HOLE;

    if( !load_resize_bitmap() )
    {
        rb->lcd_clear_display();
        rb->splash(HZ*2,"Failed to load bitmap!");
        return PLUGIN_OK;
    }

    /* Calculate possible font sizes and text positions */
    rb->lcd_setfont(FONT_UI);
    rb->lcd_getstringsize("15", &w, &h);
    if ((w > (SPOTS_WIDTH-2)) || (h > (SPOTS_HEIGHT-2)))
        num_font = FONT_SYSFIXED;

#if LCD_WIDTH > LCD_HEIGHT
    rb->lcd_getstringsize("Moves", &w, &h);
    if (w > (LCD_WIDTH-IMAGE_WIDTH-1))
        moves_font = FONT_SYSFIXED;
    rb->lcd_setfont(moves_font);
    rb->lcd_getstringsize("Moves", &w, &h);
    moves_y = 10 + h;
#else
    rb->lcd_getstringsize("Moves: 999", &w, &h);
    if ((w > LCD_WIDTH) || (h > (LCD_HEIGHT-IMAGE_HEIGHT-1)))
        moves_font = FONT_SYSFIXED;
    rb->lcd_setfont(moves_font);
    rb->lcd_getstringsize("Moves: 999", &w, &h);
    moves_y = (IMAGE_HEIGHT+1+(LCD_HEIGHT-IMAGE_HEIGHT-1)/2) - h / 2;
#endif
    for (i=0; i<NUM_SPOTS; i++)
        spots[i]=(i+1);

#ifdef HAVE_LCD_COLOR
    rb->lcd_set_background(LCD_BLACK);
    rb->lcd_set_foreground(LCD_WHITE);
    rb->lcd_set_backdrop(NULL);
#elif LCD_DEPTH > 1
    rb->lcd_set_background(LCD_WHITE);
    rb->lcd_set_foreground(LCD_BLACK);
    rb->lcd_set_backdrop(NULL);
#endif

    draw_playfield();
    rb->sleep(HZ*2);

#ifdef HAVE_MODERN_PLUGINS
    int result = puzzle_loop();

    keep_game();
    return result;
#else
    return puzzle_loop();
#endif
}

#else /* NATIVE_TOUCH */

enum { SLIDE_TICKS = HZ * 12 / 100, DRAG_PIXELS = 10 };

/* The pieces of the last move are still on their way to their places */
static struct {
    bool piece[NUM_SPOTS];
    int dx, dy;                 /* the side they come from */
    struct ui_anim way;         /* pixels left */
} sliding;
static bool dragged;            /* this touch has moved a piece */

/* ---- the default picture ---- */

enum shape_type { DISC, BLOCK, LINE };

/* In a picture 240 wide and high. A disc: its middle and radius; a block:
 * its place and size; a line: its ends. */
struct shape { unsigned char type; short x, y, w, h; ui_color color; };

/* An evening by the lake. Every tile needs something that tells it from its
 * neighbours. */
static const struct shape picture[] = {
    { DISC, 172, 118, 30, 0, 0xF9C46B }, { DISC, 172, 118, 22, 0, 0xFFE9A8 },
    { BLOCK, 8, 30, 62, 12, 0xC9D3E6 }, { BLOCK, 22, 20, 34, 18, 0xC9D3E6 },
    { BLOCK, 146, 38, 82, 12, 0xD9C9D6 }, { BLOCK, 170, 28, 34, 16, 0xD9C9D6 },
    { LINE, 196, 12, 204, 18, 0x1D2D4A }, { LINE, 204, 18, 212, 12, 0x1D2D4A },
    { LINE, 216, 20, 222, 25, 0x1D2D4A }, { LINE, 222, 25, 228, 20, 0x1D2D4A },
    /* a balloon */
    { LINE, 85, 62, 96, 88, 0x4B2E2A }, { LINE, 117, 62, 106, 88, 0x4B2E2A },
    { DISC, 101, 46, 27, 0, 0xC8413B }, { BLOCK, 94, 20, 14, 53, 0xF3E3C3 },
    { BLOCK, 94, 86, 14, 11, 0x7A4B2A },
    /* the hills */
    { DISC, 66, 236, 112, 0, 0x7A7FA3 }, { DISC, 196, 262, 124, 0, 0x5E6C93 },
    { DISC, 14, 268, 118, 0, 0x4C7A57 }, { DISC, 236, 280, 116, 0, 0x37644C },
    /* a house and a tree */
    { BLOCK, 24, 138, 30, 24, 0xEFE2C6 }, { LINE, 20, 138, 39, 125, 0xA23B2E },
    { LINE, 39, 125, 58, 138, 0xA23B2E }, { BLOCK, 35, 148, 8, 14, 0x6B4226 },
    { BLOCK, 212, 150, 6, 26, 0x5A3A22 }, { DISC, 215, 142, 15, 0, 0x2C5A34 },
    { DISC, 206, 152, 10, 0, 0x3A7040 },
    /* the lake and a boat */
    { BLOCK, -20, 188, 280, 80, 0x2B6A8E },
    { LINE, 150, 198, 196, 198, 0xF1BE74 }, { LINE, 162, 208, 186, 208, 0xF1BE74 },
    { LINE, 12, 206, 52, 206, 0x5B9DBE }, { LINE, 30, 226, 76, 226, 0x5B9DBE },
    { LINE, 192, 226, 230, 226, 0x5B9DBE },
    { LINE, 112, 214, 112, 158, 0x4B2E2A }, { LINE, 118, 168, 118, 206, 0xF7F1E3 },
    { LINE, 124, 178, 124, 206, 0xF7F1E3 }, { LINE, 130, 190, 130, 206, 0xF7F1E3 },
    { BLOCK, 90, 212, 52, 11, 0x8C3B2A },
};

/* The sky, from its top to the horizon */
#ifdef HAVE_LCD_PALETTE
#define SKY_BANDS 6             /* few colours at a time */
#else
#define SKY_BANDS 24
#endif

static ui_color sky_color(int band)
{
    return ui_mix(0x3C5E94, 0xF7A65E, band * 100 / (SKY_BANDS * 5 / 8));
}

static int picture_scaled(int length)
{
    return length * IMAGE_WIDTH / 240;
}

static void draw_shape(const struct shape *shape, int left, int top)
{
    int x = left + picture_scaled(shape->x), y = top + picture_scaled(shape->y);
    int w = picture_scaled(shape->w), h = picture_scaled(shape->h);

    switch (shape->type) {
    case DISC:
        ui_circle(x, y, w, shape->color);
        break;
    case BLOCK:
        ui_fill_round((struct rect){ x, y, w, h }, h / 3, shape->color);
        break;
    default:
        ui_line(x, y, left + w, top + h, 3, shape->color);
        break;
    }
}

/* The whole picture with its corner at left, top; only what is in the clip
 * is worked out */
static void draw_picture(int left, int top)
{
    const int height = IMAGE_HEIGHT / SKY_BANDS;

    for (int i = 0; i < SKY_BANDS; i++)
        ui_fill((struct rect){ left, top + i * height, IMAGE_WIDTH, height },
                sky_color(i));
    for (unsigned i = 0; i < ARRAYLEN(picture); i++)
        draw_shape(&picture[i], left, top);
}

/* For a player with a palette. Its dither mixes a picture from the card out
 * of full colours; what finds no place shows as the nearest that has one. */
static void share_colors(void)
{
    const ui_color drawn[] = {
        sky_color(0), 0x2B6A8E, 0x4C7A57, 0xC8413B, sky_color(3), 0xF3E3C3,
        sky_color(1), sky_color(2), 0x4B2E2A, 0x2C5A34, 0x5B9DBE, 0xF9C46B,
    };
    static const ui_color full[] = {
        0xD03020, 0x30A040, 0x2050C0, 0xF0D040, 0xE0A080, 0x40B0D0, 0x808080,
        0x703820, 0xB040A0,
    };

    if (picmode == PICMODE_NUMERALS)
        ui_use_colors(NULL, 0);
    else if (puzzle_bmp_ptr)
        ui_use_colors(full, ARRAYLEN(full));
    else
        ui_use_colors(drawn, ARRAYLEN(drawn));
}

/* ---- drawing ---- */

struct layout { struct rect board, line; };

static struct layout make_layout(void)
{
    struct rect area = ui_screen_area();
    struct layout layout;

    rect_cut_top(&area, ui_metrics.header + 2);
    layout.board = (struct rect){ (LCD_WIDTH - IMAGE_WIDTH) / 2, area.y,
                                  IMAGE_WIDTH, IMAGE_HEIGHT };
    rect_cut_top(&area, IMAGE_HEIGHT);
    layout.line = area;
    return layout;
}

static struct rect spot_rect(struct rect board, int p)
{
    return (struct rect){ board.x + p % SPOTS_X * SPOTS_WIDTH,
                          board.y + p / SPOTS_X * SPOTS_HEIGHT,
                          SPOTS_WIDTH, SPOTS_HEIGHT };
}

static void draw_numeral(struct rect r, int piece)
{
    char digits[4];

    ui_fill_round(r, 8, ui_colors.surface_high);
    ui_outline_round(r, 8, 1, ui_colors.outline);
    rb->snprintf(digits, sizeof(digits), "%d", piece);
    ui_digits(rect_centered(r, r.w, r.h / 2), digits, ui_colors.text,
              UI_CENTER);
}

static void draw_piece(struct rect r, int piece)
{
    int source_x = (piece - 1) % SPOTS_X * SPOTS_WIDTH;
    int source_y = (piece - 1) / SPOTS_X * SPOTS_HEIGHT;
    struct rect tile = rect_inset(r, 1, 1);

    if (!ui_visible(r))
        return;
    if (picmode == PICMODE_NUMERALS) {
        draw_numeral(tile, piece);
        return;
    }
    struct rect previous = ui_clip(tile);
    if (puzzle_bmp_ptr)
        ui_image(r, puzzle_bmp_ptr + source_y * IMAGE_WIDTH + source_x,
                 IMAGE_WIDTH);
    else
        draw_picture(r.x - source_x, r.y - source_y);
    ui_clip_restore(previous);
}

static void draw_board(struct rect board)
{
    bool moving = ui_anim_running(&sliding.way);
    bool finished = puzzle_finished() && !moving;
    int way = ui_anim_value(&sliding.way);

    ui_fill(board, ui_colors.surface);
    for (int p = 0; p < NUM_SPOTS; p++) {
        struct rect r = spot_rect(board, p);

        if (moving && sliding.piece[p])
            r = rect_offset(r, way * sliding.dx, way * sliding.dy);
        /* the last piece comes with the solution */
        if (spots[p] != HOLE_ID ||
            (finished && picmode != PICMODE_NUMERALS))
            draw_piece(r, spots[p]);
    }
    if (moving)
        for (int p = 0; p < NUM_SPOTS; p++)
            if (sliding.piece[p])
                ui_animate(rect_union(
                    spot_rect(board, p),
                    rect_offset(spot_rect(board, p),
                                sliding.dx * SPOTS_WIDTH,
                                sliding.dy * SPOTS_HEIGHT)));
}

static void game_draw(void)
{
    struct rect area = ui_screen_area();
    struct layout layout = make_layout();
    char text[48];

    ui_header(&area, ui_tr(SLIDING_PUZZLE_NAME), true);
    draw_board(layout.board);
    rb->snprintf(text, sizeof(text), ui_tr(SLIDING_PUZZLE_MOVES), moves);
    if (!puzzle_finished())
        ui_text(layout.line, text, ui_colors.text, UI_LEFT);
    else if (moves == 0)
        ui_text(layout.line, ui_tr(SLIDING_PUZZLE_START), ui_colors.accent,
                UI_CENTER);
    else {
        ui_text(layout.line, text, ui_colors.text, UI_RIGHT);
        ui_text(layout.line, ui_tr(SLIDING_PUZZLE_SOLVED), ui_colors.positive,
                UI_LEFT);
    }
}

/* ---- moves ---- */

static int spot_at(int x, int y)
{
    struct rect board = make_layout().board;

    if (!rect_contains(board, x, y))
        return -1;
    return (y - board.y) / SPOTS_HEIGHT * SPOTS_X +
           (x - board.x) / SPOTS_WIDTH;
}

/* The way from a spot to the hole if they share a row or a column */
static bool way_to_hole(int p, int *dx, int *dy)
{
    int across = hole % SPOTS_X - p % SPOTS_X;
    int down = hole / SPOTS_X - p / SPOTS_X;

    if (p < 0 || (across == 0) == (down == 0))
        return false;
    *dx = across > 0 ? 1 : across < 0 ? -1 : 0;
    *dy = down > 0 ? 1 : down < 0 ? -1 : 0;
    return true;
}

/* The piece at p and those between it and the hole move one place */
static void slide_from(int p)
{
    int dx, dy;

    if (!way_to_hole(p, &dx, &dy))
        return;
    memset(&sliding, 0, sizeof(sliding));
    sliding.dx = -dx;
    sliding.dy = -dy;
    while (hole != p) {
        sliding.piece[hole] = true;
        move_into_hole(hole - dx - dy * SPOTS_X);
    }
    ui_anim_start(&sliding.way, SPOTS_WIDTH, 0, SLIDE_TICKS, UI_EASE_OUT);
    ui_redraw();
}

static void shuffle(void)
{
    sliding.way.duration = 0;
    shuffle_spots();
    ui_redraw();
}

static void tap(int x, int y)
{
    int p = spot_at(x, y);

    if (p < 0)
        return;
    if (puzzle_finished())
        shuffle();
    else
        slide_from(p);
}

/* A piece can be pushed towards the hole as well as tapped */
static void drag(const struct ui_event *event)
{
    int p = spot_at(event->start_x, event->start_y);
    int dx, dy;

    if (dragged || puzzle_finished() || !way_to_hole(p, &dx, &dy))
        return;
    if ((event->x - event->start_x) * dx +
        (event->y - event->start_y) * dy < DRAG_PIXELS)
        return;
    dragged = true;
    slide_from(p);
}

/* ---- the menu ---- */

static void choose_picture(void)
{
    enum picmodes before = picmode, modes[PICMODE_LAST_XXX];
    const char *names[PICMODE_LAST_XXX];
    int count = 0, selected = 0;

    for (int mode = 0; mode < PICMODE_LAST_XXX; mode++) {
        if (mode == PICMODE_INITIAL_PICTURE && !initial_bmp_path)
            continue;
        if (mode == (int)picmode)
            selected = count;
        names[count] = ui_tr(picmode_descriptions[mode]);
        modes[count++] = mode;
    }
    int chosen = ui_choose(ui_tr(SLIDING_PUZZLE_PICTURE), names, count,
                           selected);
    if (chosen < 0)
        return;
    picmode = modes[chosen];
    if (!load_resize_bitmap()) {
        ui_toast(ui_tr(SLIDING_PUZZLE_NO_PICTURE));
        picmode = before;
        load_resize_bitmap();
    }
    share_colors();
}

static void open_menu(void)
{
    const char *const entries[] = {
        ui_tr(SLIDING_PUZZLE_SHUFFLE), ui_tr(SLIDING_PUZZLE_PICTURE),
    };
    const struct ui_app_menu menu = {
        .title = ui_tr(SLIDING_PUZZLE_NAME), .entries = entries,
        .count = ARRAYLEN(entries),
        .help = ui_tr(SLIDING_PUZZLE_HELP),
        .about = ui_tr(SLIDING_PUZZLE_ABOUT),
    };

    switch (ui_app_menu(&menu)) {
    case 0:
        shuffle();
        break;
    case 1:
        choose_picture();
        break;
    default:
        break;
    }
}

/* A game controller moves pieces as the keys do: one, that way */
static bool controller_event(const struct ui_event *event)
{
    int column = hole % SPOTS_X, row = hole / SPOTS_X;

    switch (event->type) {
    case UI_KEY_LEFT:
        column++;
        break;
    case UI_KEY_RIGHT:
        column--;
        break;
    case UI_KEY_UP:
        row++;
        break;
    case UI_KEY_DOWN:
        row--;
        break;
    case UI_KEY_SELECT:
        if (puzzle_finished())
            shuffle();
        return true;
    default:
        return false;
    }
    if (column >= 0 && column < SPOTS_X && row >= 0 && row < SPOTS_Y &&
        !puzzle_finished())
        slide_from(row * SPOTS_X + column);
    return true;
}

static bool game_event(const struct ui_event *event)
{
    switch (event->type) {
    case UI_TOUCH_DOWN:
        dragged = false;
        return false;
    case UI_TOUCH_DRAG:
        drag(event);
        return false;                   /* slide_from() redraws */
    case UI_TOUCH_UP:                   /* a slow tap */
        if (!dragged && spot_at(event->x, event->y) ==
                        spot_at(event->start_x, event->start_y))
            tap(event->x, event->y);
        return false;
    case UI_TOUCH_TAP:
        tap(event->x, event->y);
        return false;
    case UI_KEY_MENU:
        open_menu();
        return true;
    default:
        return controller_event(event);
    }
}

static bool board_owns_drag(int x, int y)
{
    return x >= UI_BACK_EDGE && spot_at(x, y) >= 0;
}

static void leave(enum plugin_status status)
{
    (void)status;
    keep_game();
}

static const struct ui_screen game_screen = {
    .name = "game", .enter = share_colors, .draw = game_draw,
    .event = game_event, .owns_drag = board_owns_drag,
};

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_app sliding_puzzle = {
        .name = "sliding_puzzle", .first = &game_screen,
        .leave = leave, .uses_plugin_buffer = true,
        .texts = &sliding_puzzle_texts,
    };

    initial_bmp_path = parameter;
    ui_texts_load(sliding_puzzle.texts);
    img_buf = ui_plugin_memory(&img_buf_len);
    picmode = parameter ? PICMODE_INITIAL_PICTURE : PICMODE_DEFAULT_PICTURE;
    if (!load_resize_bitmap()) {
        rb->splash(HZ*2, ui_tr(SLIDING_PUZZLE_LOAD_FAILED));
        return PLUGIN_OK;
    }
    for (int i = 0; i < NUM_SPOTS; i++)
        spots[i] = i + 1;
    go_on();
    return ui_run(&sliding_puzzle);
}

#endif /* NATIVE_TOUCH */
