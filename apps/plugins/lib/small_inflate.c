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
#ifdef PLUGIN
#include "plugin.h"
#define crc_32r rb->crc_32r
#endif
#include "small_inflate.h"
#include "../../../firmware/include/adler32.h"
#include "../../../firmware/include/crc32.h"

/* The checksum at the end of a zlib stream isn't looked at: a png file has its
 * own, and a zip file has no zlib streams. */
#define adler_32(data, size, sum) (sum)
#define INFLATE_SMALL_TABLES
#include "../../../firmware/common/inflate.c"

_Static_assert(INFLATE_SMALL_SIZE <= sizeof(struct inflate_memory), "INFLATE_MEMORY_SIZE");
