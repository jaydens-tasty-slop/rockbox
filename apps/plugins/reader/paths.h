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
/* Names of files in a book, and the links between them. */
#ifndef READER_PATHS_H
#define READER_PATHS_H

#include "flat_text.h"

/* Never 0. */
uint32_t text_hash(const char *text);
/* Cuts what doesn't fit. */
void copy_text(char *to, const char *from, size_t size);
/* Turns %20 and the like into the characters they stand for. */
void decode_percent(char *text);
/* Joins folder and link into a path inside the zip, without . and .. parts. */
void resolve_path(char *path, size_t size, const char *folder, const char *link);
/* Where a link in the file goes, or in a folder's name with its slash. Changes href. */
struct flat_link link_target(const char *file, char *href);

#endif
