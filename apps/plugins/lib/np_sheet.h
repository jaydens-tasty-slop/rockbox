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

#ifndef _PLUGIN_LIB_NP_SHEET_H_
#define _PLUGIN_LIB_NP_SHEET_H_

#include "plugin.h"

#ifdef HAVE_TOUCH_GESTURES

/* A Now Playing sheet for touch plugins where the music keeps playing: it
 * slides down over the plugin's screen from the top, following the finger
 * that pulls it, and snaps open or shut. It shows the track, a progress
 * line, previous / play-pause / next, the volume with - and +, and a row to
 * open the full Now Playing screen. It closes on Back (the key or the swipe
 * in from the left edge), a tap below it or a drag up on it; the swipe up
 * from the bottom edge is Home.
 *
 * The sheet knows nothing of the plugin. It draws in the UI font and takes
 * its colours from the style (LCD_RGBPACK values). */

struct np_sheet_style
{
    unsigned bg;        /* what dims the screen below the sheet */
    unsigned surface;   /* the sheet */
    unsigned hi;        /* the buttons */
    unsigned hair;      /* tracks, the grabber */
    unsigned text;      /* the title, icons */
    unsigned dim;       /* the artist, times, level */
    unsigned accent;    /* play, the progress, the last row */
};

enum np_sheet_result
{
    NP_SHEET_CLOSED,    /* back to the plugin */
    NP_SHEET_OPEN_WPS,  /* "Open Now Playing": the plugin returns
                           PLUGIN_GOTO_WPS */
    NP_SHEET_HOME,      /* the Home swipe (or the back key held) */
    NP_SHEET_USB,       /* USB was connected */
};

struct np_sheet_cfg
{
    struct np_sheet_style style;
    /* Called every pass of the sheet's loop, so the plugin's timers and
     * sounds keep going; true: close the sheet now (the plugin needs the
     * screen). NULL: none. */
    bool (*idle)(void *ctx);
    /* Ticks until idle wants to run again, -1 for the sheet's own pace
     * (a quarter second). NULL: none. */
    int (*wake)(void *ctx);
    /* Draw the plugin's current screen (no lcd_update); the sheet draws over
     * it. With under_buf it is called at most once a second while the
     * sheet stands still, and the moving sheet copies its last screen;
     * else for every frame. */
    void (*draw_under)(void *ctx);
    void *ctx;
    /* The raw key that closes the sheet (BUTTON_BACK; held: Home), 0 none.
     * The volume keys, where there are any, change the volume. */
    long back_button;
    /* The finger is down already, pulling the sheet from the top: it takes
     * over the touch and follows the finger (the sheet's bottom edge is
     * under it) until it lifts, then opens or closes. false: the sheet
     * slides open on its own. */
    bool pulling;
    /* Room for one screen (LCD_WIDTH * LCD_HEIGHT fb_data), or NULL: the
     * moving sheet copies the plugin's screen from it rather than calling
     * draw_under each frame. The framebuffer must hold the plugin's screen
     * when the sheet starts. */
    void *under_buf;
    size_t under_size;
};

enum np_sheet_result np_sheet_run(const struct np_sheet_cfg *cfg);

#endif /* HAVE_TOUCH_GESTURES */
#endif /* _PLUGIN_LIB_NP_SHEET_H_ */
