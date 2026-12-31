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

#ifndef _PLUGIN_LIB_APPEARANCE_H_
#define _PLUGIN_LIB_APPEARANCE_H_

#include "plugin.h"

/* The apps that draw their own screens (Clock, the on-screen pad) come in a
 * light and a dark look. By default they follow the theme: dark over a
 * dark background colour, light over a light one. Any of those apps' menus
 * can fix either, and the choice holds for all of them. */
enum appearance {
    APPEARANCE_THEME,
    APPEARANCE_LIGHT,
    APPEARANCE_DARK,
};

enum appearance appearance_get(void);
void appearance_set(enum appearance a);

/* the look to draw now */
bool appearance_dark(void);

/* Rockbox's list of the three, the current one selected; true if the
 * choice changed (redraw in the new look) */
bool appearance_menu(void);

#endif
