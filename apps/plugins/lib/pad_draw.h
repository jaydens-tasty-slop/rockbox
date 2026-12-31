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

#ifndef _PLUGIN_LIB_PAD_DRAW_H_
#define _PLUGIN_LIB_PAD_DRAW_H_

#include "plugin.h"

/* The on-screen pad (onscreen_pad.h) drawn as height-field shapes lit from
 * the top left, in a light and a dark colourway. */

enum pad_scheme { PAD_OAT, PAD_TIDEPOOL, PAD_SCHEMES };

/* take the core's layout (rb->onscreen_pad_layout()) and the framebuffer */
void pad_init(void);
const struct onscreen_pad_layout *pad_get(void);
/* Draw every state once (a few hundred ms) where the RAM allows */
void pad_prepare(int scheme);
/* Show HELD, redrawing what changed since the last call (everything when
 * ALL) and updating the LCD there; false if nothing changed */
bool pad_show(unsigned held, bool all);
#ifdef HAVE_LCD_PALETTE
/* What the pad needs in the LCD's palette, the most important first; the
 * rest is the game's. Returns how many. */
#define PAD_COLORS (LCD_PALETTE_COLORS >= 32 ? 18 : \
                    LCD_PALETTE_COLORS >= 16 ? 9 : LCD_PALETTE_COLORS / 2)
int pad_colors(int scheme, fb_data colors[PAD_COLORS]);
#endif

#endif
