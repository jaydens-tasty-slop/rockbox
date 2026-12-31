/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Video player: the 5 x 7 font of its bars and cards.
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
#ifndef OSD_FONT_H
#define OSD_FONT_H

#include "plugin.h"

/* ASCII from the space on: each letter's width and rows */
extern const uint8_t font_width[95];
extern const uint8_t font_rows[95][9];
/* The ASCII letter for each of Latin-1's from 0xc0 on */
extern const char latin1_base[];

#endif /* OSD_FONT_H */
