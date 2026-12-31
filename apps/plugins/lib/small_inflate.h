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
/* The core's inflate with a small input buffer, for plugins: 35 KB in all, and
 * no gzip files. */
#ifndef PLUGINLIB_SMALL_INFLATE_H
#define PLUGINLIB_SMALL_INFLATE_H

#include <stdint.h>
#include "../../../firmware/include/inflate.h"

#define INFLATE_INPUT_SIZE   1024

/* struct inflate is private to it: this is room enough for one. */
#define INFLATE_MEMORY_SIZE  (32768 + INFLATE_INPUT_SIZE + 1924)

struct inflate_memory
{
    uint32_t words[INFLATE_MEMORY_SIZE / 4];
};

#endif
