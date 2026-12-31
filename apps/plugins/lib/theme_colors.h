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
#ifndef _PLUGIN_LIB_THEME_COLORS_H_
#define _PLUGIN_LIB_THEME_COLORS_H_

#include "plugin.h"

/* What a plugin's own screens are drawn in, as the theme has it.
 *
 * Every theme gives the background, text and accent, from its colour
 * settings. It can give the others too, or other values for those three,
 * in .rockbox/wps/<its status bar skin's name>/plugin_colors.txt:
 *
 *     surface: 1c2430
 *     positive: 3fb950
 */
enum theme_role {
    TC_BACKGROUND,
    TC_SURFACE,         /* cards */
    TC_SURFACE_HIGH,    /* pressed, focused */
    TC_OUTLINE,
    TC_TEXT,
    TC_TEXT_DIM,
    TC_ACCENT,
    TC_POSITIVE,        /* running, start */
    TC_NEGATIVE,        /* stop, alarm */
    TC_ON_ACCENT,       /* text on the last three */
    TC_ROLES
};

struct theme_colors {
    uint32_t rgb[TC_ROLES]; /* 0xRRGGBB */
    unsigned set;           /* bit 1u << role: the theme gives it */
};

void theme_colors_load(struct theme_colors *tc);

#endif /* _PLUGIN_LIB_THEME_COLORS_H_ */
