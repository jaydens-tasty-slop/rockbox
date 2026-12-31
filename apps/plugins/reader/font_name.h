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
/* A font's name as a picture in its own letters, for a list of fonts. */
#ifndef READER_FONT_NAME_H
#define READER_FONT_NAME_H

#include <stdbool.h>
#include <stdint.h>

#define FONT_NAME_HEIGHT    32      /* a multiple of 8 */
#define FONT_NAME_SIZE      640

struct font_name
{
    int width, height;              /* 0: there is no picture */
    /* As in the font: a byte is 8 pixels down, its lowest bit on top; first
     * the whole top row of them. */
    uint8_t bits[FONT_NAME_SIZE];
};

/* Reads only the few letters, from the file: loading the font would read
 * hundreds, and write on the card which ones it had. false: the font lacks
 * one, or it is too large. */
bool font_name_read(struct font_name *picture, const char *path, const char *name);

static inline bool font_name_pixel(const struct font_name *picture, int x, int y)
{
    return picture->bits[y / 8 * picture->width + x] >> (y % 8) & 1;
}

#endif
