/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 the Rockbox developers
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
#ifndef OGG_SKIP_H
#define OGG_SKIP_H

#include <stdbool.h>
#include <sys/types.h>

/* Seeks past the packet that starts on the Ogg page at file offset page and
 * goes on over the next ones (comments with a cover), without reading it: to
 * the page the packet after it starts on. next: how that packet starts (7
 * bytes), or NULL if none can be as large as a page.
 * false: the packet ends on its first page, or the pages aren't as they should
 * be. The file's position is as it was. */
bool ogg_skip_packet(off_t page, const char *next);

#endif /* OGG_SKIP_H */
