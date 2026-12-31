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
/* Turns a plain text file into flat text. */
#ifndef READER_PLAIN_TEXT_H
#define READER_PLAIN_TEXT_H

#include "clean_text.h"
#include "lines.h"

enum text_lines
{
    LINES_AUTOMATIC,                /* joined if they look wrapped */
    LINES_JOINED,
    LINES_AS_IT_IS,                 /* every line and space where it was */
    LINES_COUNT
};

/* How to read a file. */
struct text_options
{
    uint8_t encoding;               /* encoding.h */
    uint8_t lines;                  /* enum text_lines */
    uint8_t codepage;               /* the player's, for what isn't UTF-8; see rbunicode.h */
};

/* What unpacking needs; see struct epub_work. */
struct plain_text_work
{
    struct flat_writer writer;
    struct line_statistics statistics;
    uint8_t buffer[2048];
    char decoded[768];
};

/* In any case: .TXT too. */
bool path_has_ending(const char *path, const char *ending);
/* Will this file be shown as it is? Drawings (.nfo) are unless asked otherwise. */
bool plain_text_is_as_it_is(const char *path, struct text_options options);
enum unpack_result plain_text_unpack(const char *path, struct text_options options,
                                     const char *flat_path, struct plain_text_work *work);

#endif
