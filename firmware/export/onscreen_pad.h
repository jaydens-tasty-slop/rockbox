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
#ifndef _ONSCREEN_PAD_H_
#define _ONSCREEN_PAD_H_

#include <stdbool.h>

/* The on-screen game pad (HAVE_ONSCREEN_PAD): a d-pad, A, B, Select,
 * Start and a power key across the bottom of a touch panel, for games that
 * need buttons. While it is on, a finger that lands on it presses
 * BUTTON_PAD_* (button.c) instead of touching the screen, and the game has
 * the rows above it. */

/* the controls, as held; the d-pad can hold two (a diagonal) */
#define OSP_UP      0x001
#define OSP_DOWN    0x002
#define OSP_LEFT    0x004
#define OSP_RIGHT   0x008
#define OSP_A       0x010
#define OSP_B       0x020
#define OSP_START   0x040
#define OSP_SELECT  0x080
#define OSP_QUIT    0x100
#define OSP_DIRS    (OSP_UP | OSP_DOWN | OSP_LEFT | OSP_RIGHT)

/* where everything is, in pixels; sizes from the panel's size and dpi */
struct onscreen_pad_layout
{
    int w, h, dpi;
    int fit;                /* the most rows a game can have above it */
    int top;                /* the pad's first row now (at most fit) */
    int margin;
    int keys_bottom;        /* below the small keys' row (Select, Start, power) */
    int row_top, row_h;     /* the d-pad, A and B */
    int dpad_cx, dpad_cy, dpad_w, dpad_h;
    int d;                  /* A and B, diameter */
    int a_cx, a_cy, b_cx, b_cy;
    int cap;                /* cap height of the A and B labels */
    int sel_cx, sel_cy, start_cx, start_cy, pill_w, pill_h;
    int q_cx, q_cy, q_d;    /* the power key: quit */
};

/* The pad on, its body from row TOP: the game's canvas height, at most
 * onscreen_pad_layout()->fit; 0 turns it off */
void onscreen_pad_enable(int top);
bool onscreen_pad_enabled(void);
const struct onscreen_pad_layout *onscreen_pad_layout(void);
/* what a finger landing at (x, y) presses (OSP_*), 0 for nothing */
unsigned onscreen_pad_hit(int x, int y);
/* the controls held now (OSP_*), for drawing */
unsigned onscreen_pad_held(void);
/* From the button tick (button.c): BTN as the drivers read it (DATA: the
 * touch's position where the panel reports one finger), with the fingers
 * on the pad taken off the touchscreen and turned into BUTTON_PAD_* */
int onscreen_pad_buttons(int btn, int data);

#endif /* _ONSCREEN_PAD_H_ */
