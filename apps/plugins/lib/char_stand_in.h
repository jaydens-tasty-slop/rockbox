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
/* What to write in place of a character that a font lacks. */
#ifndef CHAR_STAND_IN_H
#define CHAR_STAND_IN_H

#include <stdint.h>

/* The longest, with its end. */
#define CHAR_STAND_IN_SIZE  6

/* ASCII that reads the same: "..." for an ellipsis, the plain letter for one
 * with an accent. Empty for what is no letter by itself, NULL if nothing will
 * do. Valid until the next call. */
const char *char_stand_in(uint32_t character);

#endif
