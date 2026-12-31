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
/* Include last. */
#ifndef READER_STRING_H
#define READER_STRING_H

#ifndef READER_HOST_TEST
/* A plugin has no C library of its own. */
#define strlen   rb->strlen
#define strcmp   rb->strcmp
#define strncmp  rb->strncmp
#define strcasecmp rb->strcasecmp
#define strcasestr rb->strcasestr
#define strstr   rb->strstr
#define strchr   rb->strchr
#undef memchr
#undef strrchr
#define strrchr  rb->strrchr
#define memchr   rb->memchr
#define memcmp   rb->memcmp
#endif

#endif
