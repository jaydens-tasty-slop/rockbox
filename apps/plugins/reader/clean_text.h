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
/* Makes any bytes valid UTF-8, so that nothing after it has to doubt a text.
 * Bytes that aren't UTF-8 are read as Windows-1252 (Latin-1 with quotes and
 * dashes), which is what old text files and some books use. */
#ifndef READER_CLEAN_TEXT_H
#define READER_CLEAN_TEXT_H

#include <stdbool.h>
#include <stdint.h>

/* Gets the text in pieces of any size, cut between characters. */
typedef void (*clean_text_function)(void *context, const char *text, int size);

struct text_cleaner
{
    clean_text_function send;
    void *context;
    int held_size;
    uint8_t held[4];                /* a character that isn't complete yet */
};

void clean_start(struct text_cleaner *cleaner, clean_text_function send, void *context);
void clean_feed(struct text_cleaner *cleaner, const char *data, int size);
void clean_finish(struct text_cleaner *cleaner);

/* Is this UTF-8? A character may be cut off at the end. */
bool clean_is_utf8(const uint8_t *data, int size);

/* Drops the start of a character that was cut off at the end. */
void clean_cut_end(char *text);

#endif
