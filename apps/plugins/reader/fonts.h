/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 The Rockbox YP3 port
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
/* The fonts a book can be read in, and their widths for the layout. */
#ifndef READER_FONTS_H
#define READER_FONTS_H

#include "font_name.h"
#include "layout.h"

#define FONTS_PLAYER   0            /* family 0: the font the player uses */
#define FONTS_LARGE    1            /* has large sizes, but only Latin letters */
#define FONTS_HEAVY    2            /* thickened, its letters would fill up */
#define FONTS_FIXED    4            /* letters of one width, for drawings and tables */
#define FONTS_SIZES    8

/* The player's font cache is smaller than a page's letters, so asking it for a
 * width means reading the card. Going back a page in Chinese measures some
 * thousands of letters. */
#define FONTS_KEPT_WIDTHS 0x500     /* up to here: Latin, Greek and Cyrillic */
#define FONTS_WIDE_START  0x2000    /* from here on nearly all have one width */
#define FONTS_WIDE_END    0x10000
struct font_widths
{
    uint8_t of[FONTS_KEPT_WIDTHS];
    uint8_t wide;                   /* that width */
    uint8_t is_wide[(FONTS_WIDE_END - FONTS_WIDE_START) / 8];  /* bits: known to have it */
};
/* Memory for those of the regular and the bold font, or NULL for none. What is
 * in it doesn't matter. */
void fonts_keep_widths(struct font_widths *two);
/* Before a page is laid out: the player's font for letters that others lack
 * comes and goes with its memory, and widths and stand-ins with it. */
void fonts_check_widths(void);

int fonts_family_count(void);       /* with the player's own */
const char *fonts_family_name(int family);
/* The family's sizes that are on the card, smallest first; returns how many. */
int fonts_family_sizes(int family, int sizes[FONTS_SIZES]);
/* Its name in its own letters, about this high. false: the family isn't on the
 * card. A picture of no height: the name can't be drawn so. */
bool fonts_read_name(int family, int size, struct font_name *picture);

/* Loads the family in this size, or the nearest one it has. Falls back to the
 * player's font. Returns the size loaded, 0 for the player's font. */
int fonts_load(int family, int size);
void fonts_unload(void);

/* For the layout: with stand-ins for the characters that a font lacks, and
 * that the player's own font for those has not either. */
struct layout_font fonts_for_layout(void);
/* The font to draw a layout style in. */
int fonts_id(int style);
/* The font has no bold one beside it: embolden by drawing twice. */
bool fonts_lacks(int style);
/* ... unless its strokes are thick already: then the gap alone must do. */
bool fonts_can_thicken(void);
/* Extra space after each letter: letters drawn twice would touch in a small
 * font. The layout's widths include it. */
int fonts_letter_gap(int style);
/* Below this height a letter has too few pixels to lean or to thicken. */
#define FONTS_SMALL 15

#endif
