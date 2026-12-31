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
/* The encodings of old text files, for those that aren't UTF-8. */
#ifndef READER_ENCODING_H
#define READER_ENCODING_H

#include "reader_io.h"

/* Automatic is UTF-8, or the player's codepage for a file that isn't; single bytes
 * that aren't UTF-8 are Windows-1252 (clean_text.h). */
enum { ENCODING_AUTOMATIC, ENCODING_DOS };

#define ENCODING_COUNT 15

/* The one for a codepage of the player's. Automatic for Latin-1, which
 * Windows-1252 has all of, and for UTF-8. */
int encoding_of_codepage(int codepage);
/* Turns bytes into UTF-8, for all encodings but the automatic one. Returns
 * the size of the text, and in *size how many of the bytes it took: maybe
 * not all, for want of room or because the last character isn't whole. */
int encoding_decode(int encoding, const uint8_t *from, int *size, bool is_last, char *to, int room);

#endif
