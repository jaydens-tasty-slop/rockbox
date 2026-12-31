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
#ifndef INVISIBLE_CHARS_H
#define INVISIBLE_CHARS_H

#include <stdbool.h>
#include <stdint.h>

#define SOFT_HYPHEN             0x00ad
#define ZERO_WIDTH_SPACE        0x200b  /* a line may end after it */
#define ZERO_WIDTH_NON_JOINER   0x200c
#define ZERO_WIDTH_JOINER       0x200d
#define WORD_JOINER             0x2060  /* no line ends beside it */
#define ZERO_WIDTH_NO_BREAK     0xfeff  /* the same, older */

/* Characters that only tell how others are written, joined or parted. Many
 * fonts have none of them, and would show a box. */
static inline bool is_invisible_char(uint32_t c)
{
    if (c < SOFT_HYPHEN)
        return false;
    return c == SOFT_HYPHEN
        || (c >= ZERO_WIDTH_SPACE && c <= 0x200f)   /* to the direction marks */
        || (c >= 0x202a && c <= 0x202e)             /* directions */
        || (c >= WORD_JOINER && c <= 0x206f)        /* to more directions */
        || (c >= 0xfe00 && c <= 0xfe0f)             /* as text or as a picture */
        || c == ZERO_WIDTH_NO_BREAK;
}

#endif /* INVISIBLE_CHARS_H */
