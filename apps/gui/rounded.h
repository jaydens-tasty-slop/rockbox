/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 The Rockbox contributors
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
#ifndef _GUI_ROUNDED_H_
#define _GUI_ROUNDED_H_

/* Drawing helpers for HAVE_SKIN_FX popups (yes/no, splash) on the main
 * colour LCD. vp must be the LCD's current viewport; coordinates are
 * relative to it. */
#include <stdbool.h>
struct viewport;

/* a filled rounded rectangle in colour (native), its corners anti-aliased
 * into the viewport's background colour (over_bg: the same pixels on every
 * redraw) or into what is already on the screen (drawn once only) */
/* The radius a W x H rounded rectangle is drawn with: R, at most half its
 * shorter side and the largest corner drawn, at least 0 */
int rounded_radius(int r, int w, int h);

void fill_rounded_rect(struct viewport *vp, int x, int y, int w, int h,
                       int r, unsigned colour, bool over_bg);

/* darken the current viewport towards black by level/16 (a scrim) */
void dim_viewport(struct viewport *vp, int level);

/* c1 mixed towards c2 by frac/256, native colours */
unsigned mix_native(unsigned c1, unsigned c2, int frac);

/* black or white, whichever reads better on colour */
unsigned text_on_native(unsigned colour);

#endif
