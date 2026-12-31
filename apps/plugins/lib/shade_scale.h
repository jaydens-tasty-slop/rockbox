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
#ifndef _PLUGIN_LIB_SHADE_SCALE_H_
#define _PLUGIN_LIB_SHADE_SCALE_H_

#include "plugin.h"

/* Enlarge a small monochrome or grey picture (an Arduboy's 128x64) by any
 * factor from 1 up, each pixel of the panel mixing the source pixels it
 * covers: at a factor that isn't whole, plain copying gives columns of
 * uneven width. One picture at a time. */

#define SHADE_LEVELS 24     /* from the background to the foreground; halves
                             * and thirds are whole */
#define SHADE_MAX_WIDTH 128 /* of the source */

/* write source row y's pixels, 0..SHADE_LEVELS each */
typedef void (*shade_row_fn)(int y, uint8_t *levels);

void shade_scale_init(int src_width, int src_height,
                      int x, int y, int width, int height);
/* R, G, B */
void shade_scale_colors(const unsigned char fg[3], const unsigned char bg[3]);
/* draw the picture and update the LCD there */
void shade_scale_draw(shade_row_fn row);

#endif
