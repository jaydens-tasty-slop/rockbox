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
/* What the reader keeps on the card: settings, places and recent books. */
#ifndef READER_STORAGE_H
#define READER_STORAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "plugin.h"

#define READER_DATA_DIR      PLUGIN_APPS_DATA_DIR "/reader"
#define READER_FLAT_FILE     READER_DATA_DIR "/chapter.txt"
#define READER_OWNER_FILE    READER_DATA_DIR "/chapter.id"
#define READER_SCRATCH_FILE  READER_DATA_DIR "/scratch.tmp"
#define READER_PICTURE       "picture"      /* and the ending it has in the book */

enum reader_spacing { SPACING_TIGHT, SPACING_NORMAL, SPACING_WIDE, SPACING_COUNT };

struct font_choice
{
    int32_t family;
    int32_t size;
};

struct reader_settings
{
    uint32_t version;
    struct font_choice fonts[2];    /* [1]: for text shown as it is */
    int32_t spacing;
    int32_t justify;
    int32_t knows_keys;             /* the hint on the first page was seen */
    int32_t words_a_minute;
    int32_t display_goes_off;       /* as in the player's settings, while a book is open */
};

#define SLOWEST_WORDS        100
#define FASTEST_WORDS        1000

#define RECENT_BOOKS         12
#define RECENT_TITLE_SIZE    96

struct recent_book
{
    char path[MAX_PATH];
    char title[RECENT_TITLE_SIZE];
    int32_t progress;               /* thousandths */
};

extern struct reader_settings reader_settings;

/* False if the file is missing or has another size. */
bool storage_load(const char *path, void *data, size_t size);
/* Is it there, but the card doesn't give it? Then it mustn't be replaced. */
bool storage_is_unreadable(const char *path);
/* A power cut leaves the old file or the new one. True only if the new one is
 * there. */
bool storage_save(const char *path, const void *data, size_t size);
/* For what can be made again: quicker, but a power cut can leave half of it. */
bool storage_write(const char *path, const void *data, size_t size);

void reader_settings_load(void);           /* also makes the folder */
void reader_settings_save(void);

int recent_count(void);
bool recent_get(int index, struct recent_book *book);
/* Puts the book first. False if the card couldn't take it.
 * `books` is memory for two of them. */
bool recent_add(const char *path, const char *title, int progress,
                struct recent_book *books);
/* `room` is memory for one. */
bool recent_remove(const char *path, struct recent_book *room);

#endif
